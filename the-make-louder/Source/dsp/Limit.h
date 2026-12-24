#pragma once
#include "Basics.h"

// Look-ahead true-peak limiter with a release that adapts to the music.
//
// Turning the whole sound down for every peak runs out of road: once the peaks come faster than
// the gain can come back, pushing harder changes nothing. So the gain only does part of the work,
// and leaves the tops of the peaks for the engine to shave off right after. The harder it is
// pushed, the larger that part, so it is clean at first and keeps getting louder to the end.
// Bass gets much less of it, because a shaved 808 crackles.
//
// 1. The peaks between samples are measured (8x), and the gain needed is found ahead of time.
// 2. A quick release gets out of the way after a drum hit, so the gain you add is heard.
// 3. It never lets go further than the bass allows. A held 808 gets one steady gain instead of
//    being let go and caught again on every cycle, which is what makes fast limiters crackle.
//    A slow release adds a little steadiness through dense parts.
// 4. The gain is smoothed over exactly the look-ahead, so it is always down in time.
//
// Everything is turned down together, lows included, so the balance of the mix stays put.
struct Limit
{
    static constexpr int taps = 32, phases = 8;      // between-sample detector, delay 16 samples

    // As a guard it only catches what is left over, and leaves nothing for later.
    void prepare (double sampleRate, double lookahead, bool isGuard)
    {
        rate = sampleRate; guard = isGuard;
        for (auto& l : low) l.prepare (rate, 75.0);
        bass.prepare (rate, 0.015);
        for (auto* g : { &gain, &ceiling, &punch, &on }) g->prepare (rate);
        half = std::max (8, (int) std::lround (rate * lookahead * 0.5));
        window = 2 * half;
        size = 1; while (size < window + taps + 8) size *= 2;
        for (auto& d : delay) d.assign ((size_t) size, 0.0f);
        for (auto& h : history) h.assign (2 * taps, 0.0f);
        heldValue.assign ((size_t) window + 4, 0.0f); heldTime.assign ((size_t) window + 4, 0);
        box1.assign ((size_t) half, 0.0); box2.assign ((size_t) half + 1, 0.0);
        for (int p = 1; p < phases; ++p)
        {
            double sum = 0;
            for (int i = 0; i < taps; ++i)
            {
                const double t = i - (taps / 2 - 1) - p / (double) phases, pi = 3.141592653589793;
                const double u = t / (taps / 2 + 0.5), w = 0.35 + 0.65 * std::cos (pi * 0.5 * u);
                fir[p][i] = (float) (std::sin (pi * t) / (pi * t) * w); sum += fir[p][i];
            }
            for (auto& f : fir[p]) f = (float) (f / sum);
        }
        reset();
    }

    void reset()
    {
        for (auto& l : low) l.reset();
        for (auto* g : { &gain, &ceiling, &punch, &on }) g->snap();
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        for (auto& h : history) std::fill (h.begin(), h.end(), 0.0f);
        std::fill (box1.begin(), box1.end(), 0.0); std::fill (box2.begin(), box2.end(), 0.0);
        sum1 = sum2 = 0; at1 = at2 = 0; first = count = 0; now = 0; write = hist = 0; quick = slow = 0;
        bass.reset();
    }

    // The detector's delay plus the hold and both smoothing windows.
    int latency() const { return taps / 2 + window; }

    // How much of the gain needed is left to be shaved off, all in dB.
    static float leftOver (float need, float share) { return share * need * need / (need + 4.0f); }

    // Returns the gain used on this sample. `before` gets the sound going in, lined up with x.
    // `roof` is where to shave afterwards. A guard does its own, which is next to nothing.
    float process (float* x, int channels, float* before, float& roof)
    {
        const float g = gain.next(), c = ceiling.next(), w = on.next(), p = punch.next();
        float in[2], most = 0;
        for (int i = 0; i < channels; ++i)
        {
            in[i] = x[i] + w * (x[i] * g - x[i]);
            most = std::max (most, std::abs (low[i].next (in[i])));
        }
        const float bassPeak = bass.next (most), line = c * 0.99f;

        float peak = 0;
        for (int i = 0; i < channels; ++i)
        {
            const float v = in[i];
            delay[i][(size_t) write] = v;
            auto& h = history[i];
            h[(size_t) hist] = h[(size_t) (hist + taps)] = v;
            const float* s = h.data() + hist + 1;             // oldest first
            peak = std::max (peak, std::abs (s[taps / 2 - 1]));
            float near = 0;
            for (int t = taps / 2 - 4; t < taps / 2 + 4; ++t) near = std::max (near, std::abs (s[t]));
            if (near * 2.5f < c) continue;                    // far too low to matter between samples
            for (int q = 1; q < phases; ++q)
            {
                float y = 0;
                for (int t = 0; t < taps; ++t) y += s[t] * fir[q][t];
                peak = std::max (peak, std::abs (y));
            }
        }
        delay[2][(size_t) write] = c; delay[3][(size_t) write] = w;
        hist = (hist + 1) % taps;

        const float need = peak > line ? gainToDb (peak / line) : 0.0f;
        const float bassNeed = bassPeak > line ? gainToDb (bassPeak / line) : 0.0f, share = guard ? 0.0f : 0.5f + 0.5f * p;
        const float held = hold (std::max (need - leftOver (need, share), std::min (need, bassNeed - 0.4f * leftOver (bassNeed, share))));

        // Quick part: 60 ms (smooth), 15 ms (middle), 4 ms (punchy), down to what the bass needs.
        const float fall = 1.0f / (0.06f * std::exp (-2.708f * p) * (float) rate);
        const float floor = std::min (quick, std::max (bassNeed - 0.4f * leftOver (bassNeed, share), 0.5f * slow));
        quick = held > quick ? held : std::max (held, quick - (quick - floor) * fall);
        slow += (held - slow) * (held > slow ? 1.0f / (0.18f * (float) rate) : 1.0f / (0.3f * (float) rate));

        const float db = smooth (std::max (quick, held));
        const float reduce = db > 1.0e-4f ? dbToGain (-db) : 1.0f;

        // The ceiling and the power switch as they were when this sample came in, so changing them
        // never cuts into sound that was prepared for the old setting.
        const int read = (write - latency() + size) & (size - 1);
        const float then = delay[3][(size_t) read], used = 1.0f + then * (reduce - 1.0f);
        roof = delay[2][(size_t) read] + (1.0f - then) * 100.0f;
        for (int i = 0; i < channels; ++i)
        {
            const float d = delay[i][(size_t) read];
            before[i] = d;
            const float y = d * used;
            x[i] = guard ? std::min (roof, std::max (-roof, y)) : y;
        }
        write = (write + 1) & (size - 1);
        return used;
    }

    Glide gain, ceiling, punch, on;

private:
    float hold (float v)        // highest value, held for the whole look-ahead
    {
        const int cap = (int) heldValue.size();
        while (count > 0 && heldValue[(size_t) ((first + count - 1) % cap)] <= v) --count;
        const int at = (first + count) % cap;
        heldValue[(size_t) at] = v; heldTime[(size_t) at] = now; ++count;
        while (now - heldTime[(size_t) first] > window + 1) { first = (first + 1) % cap; --count; }
        ++now;
        return heldValue[(size_t) first];
    }

    float smooth (float v)      // two moving averages in a row, together one window long
    {
        sum1 += v - box1[(size_t) at1]; box1[(size_t) at1] = v; at1 = (at1 + 1) % (int) box1.size();
        const double m = sum1 / (double) box1.size();
        sum2 += m - box2[(size_t) at2]; box2[(size_t) at2] = m; at2 = (at2 + 1) % (int) box2.size();
        return (float) std::max (0.0, sum2 / (double) box2.size());
    }

    double rate = 48000;
    bool guard = false;
    LowEnd low[2];
    Peak bass;
    float quick = 0, slow = 0;
    float fir[phases][taps] = {};
    std::vector<float> delay[4], history[2], heldValue;
    std::vector<long long> heldTime;
    std::vector<double> box1, box2;
    double sum1 = 0, sum2 = 0;
    int half = 72, window = 144, size = 256, write = 0, hist = 0, at1 = 0, at2 = 0, first = 0, count = 0;
    long long now = 0;
};
