#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <atomic>

// Loudness by the broadcast standard (ITU-R BS.1770 / EBU R128): K-weighting, 400 ms and
// 3 s windows, and a gated figure for the whole song.
struct Loudness
{
    static constexpr float silence = -70.0f;

    void prepare (double rate)
    {
        const double pi = 3.141592653589793;
        {   // shelf
            const double k = std::tan (pi * 1681.974450955533 / rate), q = 0.7071752369554196, vh = std::pow (10.0, 3.999843853973347 / 20.0), vb = std::pow (vh, 0.4996667741545416), a0 = 1 + k / q + k * k;
            shelf = { (vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0 };
        }
        {   // high-pass
            const double k = std::tan (pi * 38.13547087602444 / rate), q = 0.5003270373238773, a0 = 1 + k / q + k * k;
            cut = { 1, -2, 1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0 };
        }
        hop = std::max (1, (int) std::lround (rate * 0.1));
        reset();
    }
    void reset()
    {
        state = {}; energy = 0; n = 0; filled = at = 0; blocks.fill (0); bins.fill (0);
        momentary = shortTerm = whole = silence; shortEnergy = 0;
    }
    void restartWhole() { bins.fill (0); whole = silence; }

    // K-weighted power of one sample, for anyone who keeps their own windows.
    double power (const float* x, int channels)
    {
        double e = 0;
        for (int c = 0; c < channels; ++c)
        {
            auto& s = state[(size_t) c];
            const double y = run (cut, s[1], run (shelf, s[0], x[c]));
            e += y * y * (channels == 1 ? 2.0 : 1.0);     // a mono track plays from both speakers
        }
        return e;
    }

    void add (const float* x, int channels)
    {
        energy += power (x, channels);
        if (++n < hop) return;
        blocks[(size_t) at] = energy / n; at = (at + 1) % 30; filled = std::min (30, filled + 1);
        energy = 0; n = 0;
        const double m = mean (4);
        momentary = toLufs (m); shortEnergy = mean (30); shortTerm = toLufs (shortEnergy);
        if (filled >= 4 && momentary > silence)
        {
            ++bins[(size_t) std::min (799, (int) ((momentary - silence) * 10.0f))];
            whole = gated();
        }
    }

    float momentary = silence, shortTerm = silence, whole = silence;
    double shortEnergy = 0;

private:
    struct Filter { double b0, b1, b2, a1, a2; };
    using Pair = std::array<double, 2>;
    static double run (const Filter& f, Pair& s, double x)
    {
        const double y = f.b0 * x + s[0];
        s[0] = f.b1 * x - f.a1 * y + s[1]; s[1] = f.b2 * x - f.a2 * y;
        return y;
    }
    static float toLufs (double e) { return e > 1.0e-9 ? std::max (silence, (float) (-0.691 + 10 * std::log10 (e))) : silence; }
    static double toEnergy (int bin) { return std::pow (10.0, (silence + (bin + 0.5) * 0.1 + 0.691) / 10.0); }
    double mean (int count) const
    {
        count = std::min (count, filled);
        double s = 0; for (int i = 1; i <= count; ++i) s += blocks[(size_t) ((at - i + 30) % 30)];
        return count ? s / count : 0;
    }
    float gated() const
    {
        auto average = [this] (int from) { double s = 0; long long k = 0; for (int i = from; i < 800; ++i) if (bins[(size_t) i]) { s += bins[(size_t) i] * toEnergy (i); k += bins[(size_t) i]; } return k ? s / (double) k : 0.0; };
        const float gate = toLufs (average (0)) - 10.0f;
        return toLufs (average (std::max (0, (int) ((gate - silence) * 10.0f))));
    }

    Filter shelf {}, cut {};
    std::array<std::array<Pair, 2>, 2> state {};
    std::array<double, 30> blocks {};
    std::array<int, 800> bins {};
    double energy = 0;
    int hop = 4800, n = 0, at = 0, filled = 0;
};
