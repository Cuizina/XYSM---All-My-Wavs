#pragma once
#include "Loudness.h"
#include <atomic>
#include <cstdint>
#include <vector>

// Everything that is measured while the sound plays, also with the window closed. It only listens.
// The window reads the results from the atomics, and the sound itself from the ring.
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
    double operator() (double x) { const double y = b0 * x + s1; s1 = b1 * x - a1 * y + s2; s2 = b2 * x - a2 * y; return y; }
    void clear() { s1 = s2 = 0; }
    static Biquad make (bool high, double hz, double rate)          // Butterworth, 12 dB per octave
    {
        const double k = std::tan (3.141592653589793 * std::min (hz, rate * 0.45) / rate), q = 1.4142135623730951, n = 1 / (1 + q * k + k * k);
        Biquad f; const double g = high ? n : k * k * n;
        f.b0 = g; f.b1 = high ? -2 * g : 2 * g; f.b2 = g; f.a1 = 2 * (k * k - 1) * n; f.a2 = (1 - q * k + k * k) * n; return f;
    }
};

// Lows under 150 Hz, highs over 2.5 kHz, mids between them.
struct ThreeBands
{
    void prepare (double rate) { low = Biquad::make (false, 150, rate); midUp = Biquad::make (true, 150, rate); midDown = Biquad::make (false, 2500, rate); high = Biquad::make (true, 2500, rate); }
    void split (double x, double* out) { out[0] = low (x); out[1] = midDown (midUp (x)); out[2] = high (x); }
    Biquad low, midUp, midDown, high;
};

// The peaks between the samples: the sound at four times the rate, 24 points of it per value.
struct TruePeak
{
    static constexpr int taps = 24;
    TruePeak()
    {
        for (int p = 0; p < 3; ++p)
        {
            double sum = 0;
            for (int k = 0; k < taps; ++k)
            {
                const double x = k - (taps / 2 - 1) - (p + 1) * 0.25, u = x / (taps / 2), pi = 3.141592653589793;
                const double w = std::abs (u) < 1 ? 0.42 + 0.5 * std::cos (pi * u) + 0.08 * std::cos (2 * pi * u) : 0.0;
                h[p][k] = (float) (std::sin (pi * x) / (pi * x) * w); sum += h[p][k];
            }
            for (auto& v : h[p]) v = (float) (v / sum);
        }
    }
    void clear() { past.fill (0); at = 0; }
    float operator() (float x)
    {
        past[(size_t) at] = past[(size_t) (at + taps)] = x; at = (at + 1) % taps;
        const float* s = past.data() + at; float top = std::abs (x);
        for (auto& f : h) { float y = 0; for (int k = 0; k < taps; ++k) y += f[k] * s[k]; top = std::max (top, std::abs (y)); }
        return top;
    }
    float h[3][taps];
    std::array<float, 2 * taps> past {};
    int at = 0;
};

struct Meter
{
    static constexpr float none = -100.0f;
    static constexpr int ringSize = 1 << 16;

    void prepare (double newRate, int newChannels)
    {
        newChannels = std::max (1, std::min (2, newChannels));
        if (newRate == rate.load() && newChannels == channels) return;       // the same song goes on
        channels = newChannels; loudness.prepare (newRate);
        for (auto& b : bands) b.prepare (newRate);
        for (auto& t : peaks) t.clear();
        slow = 1 - std::exp (-1 / (0.25 * newRate)); wide = 1 - std::exp (-1 / (0.4 * newRate)); hop = std::max (1, (int) (newRate * 0.1));
        ll = rr = lr = 0; for (auto& e : energy) e[0] = e[1] = 0;
        recent.fill (0); hopTop = 0; n = at = 0; top = 0; startOver = false; rate = newRate; publish();
    }

    void listen (const float* left, const float* right, int count)
    {
        if (rate.load() <= 0) return;
        if (startOver.exchange (false)) { loudness.restartWhole(); top = 0; recent.fill (0); hopTop = 0; }
        auto w = written.load (std::memory_order_relaxed);
        for (int i = 0; i < count; ++i)
        {
            float x[2] = { clean (left[i]), clean (right ? right[i] : left[i]) };
            loudness.add (x, channels);
            const float peak = channels > 1 ? std::max (peaks[0] (x[0]), peaks[1] (x[1])) : peaks[0] (x[0]);
            hopTop = std::max (hopTop, peak); top = std::max (top, peak);
            ll += (x[0] * (double) x[0] - ll) * slow; rr += (x[1] * (double) x[1] - rr) * slow; lr += (x[0] * (double) x[1] - lr) * slow;
            double m[3], s[3]; bands[0].split ((x[0] + x[1]) * 0.5, m); bands[1].split ((x[0] - x[1]) * 0.5, s);
            for (int b = 0; b < 3; ++b) { energy[b][0] += (m[b] * m[b] - energy[b][0]) * wide; energy[b][1] += (s[b] * s[b] - energy[b][1]) * wide; }
            ring[0][(size_t) (w & (ringSize - 1))].store (x[0], std::memory_order_relaxed); ring[1][(size_t) (w & (ringSize - 1))].store (x[1], std::memory_order_relaxed); ++w;
            if (++n >= hop) { recent[(size_t) at] = hopTop; at = (at + 1) % (int) recent.size(); hopTop = 0; n = 0; }
        }
        written.store (w, std::memory_order_release); lastBlock = count; publish();
    }

    // LUFS (-70: nothing heard yet), dB, 0 to 1
    std::atomic<float> now { -70 }, threeSeconds { -70 }, whole { -70 }, truePeak { none }, punch { none }, mono { 1 }, level { none }, width[3] {};
    std::atomic<bool> startOver { false };
    std::atomic<double> rate { 0 };
    std::atomic<int> lastBlock { 512 };
    std::atomic<std::uint64_t> written { 0 };
    std::vector<std::atomic<float>> ring[2] { std::vector<std::atomic<float>> (ringSize), std::vector<std::atomic<float>> (ringSize) };

private:
    static float clean (float x) { return std::isfinite (x) ? x : 0.0f; }     // one broken sample must not stick in the averages
    static float dB (double g) { return g > 1e-5 ? (float) (20 * std::log10 (g)) : none; }
    void publish()
    {
        now = loudness.momentary; threeSeconds = loudness.shortTerm; whole = loudness.whole; truePeak = dB (top);
        const float loudest = std::max (hopTop, *std::max_element (recent.begin(), recent.end()));
        punch = loudness.shortTerm > -60 && loudest > 1e-4f ? std::max (0.0f, dB (loudest) - loudness.shortTerm) : none;
        const double both = std::sqrt (ll * rr), more = std::max (ll, rr);
        level = dB (std::sqrt (more));
        // One side silent is not a problem in mono, so it reads as in the middle.
        mono = both > 1e-10 ? (float) std::max (-1.0, std::min (1.0, lr / both)) : 0.0f;
        if (more < 1e-9) mono = 1;
        for (int b = 0; b < 3; ++b) { const double e = energy[b][0] + energy[b][1]; width[b] = e > 1e-9 ? (float) std::sqrt (energy[b][1] / e) : 0.0f; }
    }

    Loudness loudness;
    TruePeak peaks[2];
    ThreeBands bands[2];
    double ll = 0, rr = 0, lr = 0, slow = 0, wide = 0, energy[3][2] {};
    std::array<float, 30> recent {};
    float hopTop = 0, top = 0;
    int channels = 0, hop = 4800, n = 0, at = 0;
};
