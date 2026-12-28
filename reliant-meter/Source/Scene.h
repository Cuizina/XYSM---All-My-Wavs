#pragma once
#include <juce_dsp/juce_dsp.h>
#include "dsp/Meter.h"

// What the three views show, worked out from the sound in step with the screen.
struct Scene
{
    static constexpr int bars = 64, wavePoints = 100, trails = 9, dustCount = 4200;
    static constexpr float lowest = 32, highest = 17000;

    explicit Scene (Meter& m) : meter (m) { setRate (48000); }

    // Moves on by this many seconds.
    void step (float seconds)
    {
        const double rate = meter.rate.load();
        if (rate > 0 && rate != fs) setRate (rate);
        take (seconds);
        spectrum (seconds); kick (seconds); wave (seconds);
    }

    float bar[bars] {}, hit = 0;
    std::array<std::array<float, wavePoints>, 2 * trails + 1> line {};      // newest first from lineAt
    int lineAt = 0;
    const std::array<float, wavePoints>& lineAgo (int frames) const { return line[(size_t) ((lineAt + frames) % (int) line.size())]; }
    struct Grain { float mid[3], side[3]; };
    std::array<Grain, dustCount> dust {};
    int dustAt = 0;                                     // the next one to be replaced, so the oldest
    std::uint32_t dustNumber = 0;                       // how many there have been

private:
    static constexpr int keep = 1 << 16;

    void setRate (double rate)
    {
        fs = rate; bands[0].prepare (fs); bands[1].prepare (fs);
        low = Biquad::make (false, 110, fs); smooth = Biquad::make (false, 1800, fs); turn = Biquad::make (false, 160, fs);
        const int extra = fs > 120000 ? 2 : fs > 60000 ? 1 : 0;
        shortOrder = 12 + extra; longOrder = 13 + extra;
        shortFft = std::make_unique<juce::dsp::FFT> (shortOrder); longFft = std::make_unique<juce::dsp::FFT> (longOrder);
        every = std::max (1, (int) std::lround (fs / 6000)); left.fill (0); right.fill (0); soft.fill (0); slowMid.fill (0); lows = 0; at = 0; started = false;
    }

    // The host hands over the sound in lumps. This plays it back evenly, a lump behind, and goes quiet when the host stops.
    void take (float seconds)
    {
        const auto end = meter.written.load (std::memory_order_acquire);
        const double lag = std::min (8192, meter.lastBlock.load()) + fs * 0.004;
        owed += seconds * fs;
        int count = (int) owed; owed -= count; count = std::min (count, keep / 4);
        if (end != seen) { quiet = 0; seen = end; } else quiet += seconds;
        const double ahead = (double) (std::int64_t) (end - position);
        if (! started || ahead > lag + fs * 0.25 || ahead < 0) { position = end > (std::uint64_t) lag ? end - (std::uint64_t) lag : 0; started = true; }
        else if (quiet == 0) count = std::max (0, count + (int) ((ahead - count - lag) * 0.06));
        for (int i = 0; i < count; ++i)
        {
            float l = 0, r = 0;
            if (position < end) { const auto k = (size_t) (position & (Meter::ringSize - 1)); l = meter.ring[0][k].load (std::memory_order_relaxed); r = meter.ring[1][k].load (std::memory_order_relaxed); ++position; }
            hear (l, r);
        }
    }

    void hear (float l, float r)
    {
        const double m = (l + r) * 0.5, s = (l - r) * 0.5;
        const auto k = (size_t) (at & (keep - 1));
        left[k] = l; right[k] = r; soft[k] = (float) smooth (m); slowMid[k] = (float) turn (m); ++at;
        const double b = low (m); lows += (b * b - lows) / (0.012 * fs);
        double ms[3], ss[3]; bands[0].split (m, ms); bands[1].split (s, ss);
        if (++skipped < every) return;
        skipped = 0; auto& g = dust[(size_t) dustAt]; dustAt = (dustAt + 1) % dustCount; ++dustNumber;
        for (int i = 0; i < 3; ++i) { g.mid[i] = (float) ms[i]; g.side[i] = (float) ss[i]; }
    }

    void loudOf (juce::dsp::FFT& fft, int order, std::vector<float>& out)
    {
        const int n = 1 << order; work.assign ((size_t) n * 2, 0.0f); out.assign ((size_t) n / 2, 0.0f);
        for (auto* side : { &left, &right })
        {
            std::fill (work.begin(), work.end(), 0.0f);
            for (int i = 0; i < n; ++i) work[(size_t) i] = (*side)[(size_t) ((at - (std::uint64_t) n + (std::uint64_t) i) & (keep - 1))] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n));
            fft.performFrequencyOnlyForwardTransform (work.data(), true);
            for (size_t i = 0; i < out.size(); ++i) out[i] += work[i] * work[i] * 0.5f;
        }
        for (auto& v : out) v = std::sqrt (v) * 4 / (float) n;
    }

    void spectrum (float seconds)
    {
        loudOf (*shortFft, shortOrder, high_); loudOf (*longFft, longOrder, low_);
        const auto read = [this] (const std::vector<float>& s, int order, double hz) { const double x = hz * (1 << order) / fs; const auto i = (size_t) x; return i + 1 < s.size() ? s[i] + (s[i + 1] - s[i]) * (float) (x - (double) i) : 0.0f; };
        const float rise = 1 - std::pow (0.45f, seconds * 60), fall = 1 - std::pow (0.94f, seconds * 60);
        for (int b = 0; b < bars; ++b)
        {
            const double from = lowest * std::pow (highest / lowest, b / (double) bars), to = lowest * std::pow (highest / lowest, (b + 1) / (double) bars), mid = std::sqrt (from * to);
            float v;
            if (mid < 140) v = read (low_, longOrder, mid);
            else
            {
                v = read (high_, shortOrder, mid);
                for (int i = (int) std::ceil (from * 0.98 * (1 << shortOrder) / fs), last = std::min ((int) high_.size() - 1, (int) (to * 1.02 * (1 << shortOrder) / fs)); i <= last; ++i) v = std::max (v, high_[(size_t) i]);
            }
            // Tilted up by 3.6 dB per octave, so a finished song looks about even.
            const float dB = 20 * std::log10 (v + 1e-7f) + 3.6f * (float) std::log2 (mid / 1000), y = juce::jlimit (0.0f, 1.0f, (dB + 66) / 54);
            bar[b] = y > bar[b] ? bar[b] + (y - bar[b]) * rise : std::max (y, bar[b] - 0.9f * seconds - (bar[b] - y) * fall);
        }
    }

    // A kick is a jump in the lows, measured against the biggest jumps of the last while.
    void kick (float seconds)
    {
        const float level = (float) std::sqrt (std::max (0.0, lows));
        clock += seconds; past[(size_t) pastAt] = { clock, level };
        float before = level; for (const auto& p : past) if (clock - p.first < 0.075 && p.first > 0) before = std::min (before, p.second);
        pastAt = (pastAt + 1) % (int) past.size();
        const float jump = level - before;
        usual = std::max ({ jump, usual * std::pow (0.5f, seconds / 6), 0.004f }); loudLows = std::max (level, loudLows * std::pow (0.5f, seconds / 6));
        const float x = std::min (1.0f, jump / std::max (usual * 0.9f, loudLows * 0.35f));
        hit = std::max (std::pow (x, 1.5f), hit * std::pow (0.90f, seconds * 60));
        if (hit < 0.002f) hit = 0;
    }

    // 50 ms of the sound, held still by starting it where the lows cross zero on their way up.
    void wave (float seconds)
    {
        const double unit = fs / 48000; const int half = (int) (1200 * unit), reach = (int) (700 * unit);
        const auto centre = at - (std::uint64_t) (half + reach) - 2; int best = 0; bool found = false;
        const auto value = [this] (const std::array<float, keep>& a, std::uint64_t i) { return a[(size_t) (i & (keep - 1))]; };
        for (int d = 0; d < reach && ! found; ++d) for (int way : { d, -d })
            if (value (slowMid, centre + (std::uint64_t) (std::int64_t) way - 1) < 0 && value (slowMid, centre + (std::uint64_t) (std::int64_t) way) >= 0) { best = way; found = true; break; }
        best -= (int) (0.0013 * fs);        // the filter for the lows is late by this much
        const auto& last = line[(size_t) lineAt]; const int next = (lineAt + (int) line.size() - 1) % (int) line.size(); auto& now = line[(size_t) next];
        const float follow = 1 - std::pow (0.8f, seconds * 60);
        for (int i = 0; i < wavePoints; ++i)
        {
            const int offset = best + (int) ((i / (double) (wavePoints - 1) * 2 - 1) * half);
            now[(size_t) i] = last[(size_t) i] + (value (soft, centre + (std::uint64_t) (std::int64_t) offset) - last[(size_t) i]) * follow;
        }
        lineAt = next;
    }

    Meter& meter;
    double fs = 0, owed = 0, lows = 0, clock = 0, quiet = 0;
    std::uint64_t position = 0, seen = 0, at = 0;
    bool started = false;
    std::array<float, keep> left {}, right {}, soft {}, slowMid {};
    ThreeBands bands[2];
    Biquad low, smooth, turn;
    int every = 8, skipped = 0, shortOrder = 12, longOrder = 13, pastAt = 0;
    std::unique_ptr<juce::dsp::FFT> shortFft, longFft;
    std::vector<float> work, high_, low_;
    std::array<std::pair<double, float>, 16> past {};
    float usual = 0.004f, loudLows = 0;
};
