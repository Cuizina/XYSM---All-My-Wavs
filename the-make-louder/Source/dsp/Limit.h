#pragma once
#include "Basics.h"

// Look-ahead true-peak limiter for one side, with a release that adapts to the music. Left and
// right each get their own, so a peak on one side never turns the other side down.
//
// Turning the whole sound down for every peak runs out of road: once the peaks come faster than
// the gain can come back, pushing harder changes nothing. So away from Smooth the gain only does
// part of the work, and leaves the tops of the peaks for the engine to shave off right after. The
// harder it is pushed, the larger that part. Bass gets much less of it, because a shaved 808
// crackles. At Smooth nothing is left over: the gain does it all, and nothing is ever clipped.
//
// 1. The peaks between samples are measured (8x), and the gain needed is found ahead of time.
// 2. A quick release gets out of the way after a drum hit, so the gain you add is heard.
// 3. It never lets go further than the bass allows. A held 808 gets one steady gain instead of
//    being let go and caught again on every cycle, which is what makes fast limiters crackle.
//    A slow release adds a little steadiness through dense parts.
// 4. The gain is smoothed over exactly the look-ahead, so at Smooth it is always down in time.
//    Towards Punchy it comes down later, after the front of the hit, so the hit keeps its snap.
//
// Everything on a side is turned down together, lows included, so the balance of the mix stays put.
struct Limit
{
    static constexpr int taps = 32, phases = 8;      // between-sample detector, delay 16 samples
    static constexpr float shaveAt = 0.985f;         // a hair under the ceiling, leaving room for what grows back
    static constexpr double latest = 0.006;          // how much later Punchy comes down

    // As a guard it only catches what is left over, and leaves nothing for later.
    void prepare (double sampleRate, double lookahead, bool isGuard)
    {
        rate = sampleRate; guard = isGuard;
        low.prepare (rate, 75.0);
        bass.prepare (rate, 0.015);
        for (auto* g : { &gain, &ceiling, &punch, &on }) g->prepare (rate);
        half = std::max (8, (int) std::lround (rate * lookahead * 0.5));
        window = 2 * half;
        size = 1; while (size < window + taps + 8 || size < rate * latest + 2) size *= 2;
        for (auto* d : { &sound, &ceilings, &power, &wanted }) d->assign ((size_t) size, 0.0f);
        history.assign (2 * taps, 0.0f);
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
        low.reset(); bass.reset();
        for (auto* g : { &gain, &ceiling, &punch, &on }) g->snap();
        for (auto* d : { &sound, &ceilings, &power, &wanted, &history }) std::fill (d->begin(), d->end(), 0.0f);
        std::fill (box1.begin(), box1.end(), 0.0); std::fill (box2.begin(), box2.end(), 0.0);
        sum1 = sum2 = 0; at1 = at2 = 0; first = count = 0; now = 0; write = hist = 0; quick = slow = 0; sinceOver = 0;
    }

    // The detector's delay plus the hold and both smoothing windows.
    int latency() const { return taps / 2 + window; }

    // How much of the gain needed is left to be shaved off, all in dB.
    static float leftOver (float need, float share) { return share * need * need / (need + 4.0f); }

    // Returns the gain used on this sample. `before` gets the sound going in, lined up with x.
    // `roof` is where to shave afterwards. A guard does its own, which is next to nothing.
    float process (float& x, float& before, float& roof)
    {
        const float g = gain.next(), c = ceiling.next(), w = on.next(), p = punch.next();
        const float in = x + w * (x * g - x);
        const float bassPeak = bass.next (std::abs (low.next (in))), line = c * (guard ? 0.99f : 0.98f);

        sound[(size_t) write] = in; ceilings[(size_t) write] = c; power[(size_t) write] = w;
        history[(size_t) hist] = history[(size_t) (hist + taps)] = in;
        const float* s = history.data() + hist + 1;           // oldest first
        float peak = std::abs (s[taps / 2 - 1]), near = 0;
        for (int t = taps / 2 - 4; t < taps / 2 + 4; ++t) near = std::max (near, std::abs (s[t]));
        if (near * 2.5f >= c)                                 // lower can't matter between samples
            for (int q = 1; q < phases; ++q)
            {
                float y = 0;
                for (int t = 0; t < taps; ++t) y += s[t] * fir[q][t];
                peak = std::max (peak, std::abs (y));
            }
        hist = (hist + 1) % taps;
        sinceOver = peak > line && ! on.settledAt (0) ? 0 : std::min (sinceOver + 1, 1 << 28);

        const float need = peak > line ? gainToDb (peak / line) : 0.0f;
        const float bassNeed = bassPeak > line ? gainToDb (bassPeak / line) : 0.0f;
        const float share = guard ? 0.0f : p * (2.0f - p);    // none at Smooth, most of the way by the middle
        const float bassFloor = bassNeed - 0.4f * leftOver (bassNeed, share);
        const float held = hold (std::max (need - leftOver (need, share), std::min (need, bassFloor)));

        // Quick part: 60 ms (smooth), 15 ms (middle), 4 ms (punchy), down to what the bass needs.
        const float fall = 1.0f / (0.06f * std::exp (-2.708f * p) * (float) rate);
        const float floor = std::min (quick, std::max (bassFloor, 0.5f * slow));
        quick = held > quick ? held : std::max (held, quick - (quick - floor) * fall);
        slow += (held - slow) * (held > slow ? 1.0f / (0.18f * (float) rate) : 1.0f / (0.3f * (float) rate));

        wanted[(size_t) write] = std::max (quick, held);
        const int late = guard ? 0 : (int) (p * latest * rate);
        const float db = smooth (wanted[(size_t) ((write - late + size) & (size - 1))]);
        const float reduce = db > 1.0e-4f ? dbToGain (-db) : 1.0f;

        // The ceiling and the power switch as they were when this sample came in, so changing them
        // never cuts into sound that was prepared for the old setting.
        const size_t read = (size_t) ((write - latency() + size) & (size - 1));
        const float then = power[read], used = 1.0f + then * (reduce - 1.0f);
        roof = ceilings[read] * (guard ? 1.0f : shaveAt) + (1.0f - then) * 100.0f;
        before = sound[read];
        x = before * used;
        if (guard) x = std::min (roof, std::max (-roof, x));
        write = (write + 1) & (size - 1);
        return used;
    }

    Glide gain, ceiling, punch, on;
    int sinceOver = 0;      // samples since a peak last needed anything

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
    LowEnd low;
    Peak bass;
    float quick = 0, slow = 0;
    float fir[phases][taps] = {};
    std::vector<float> sound, ceilings, power, wanted, history, heldValue;
    std::vector<long long> heldTime;
    std::vector<double> box1, box2;
    double sum1 = 0, sum2 = 0;
    int half = 72, window = 144, size = 256, write = 0, hist = 0, at1 = 0, at2 = 0, first = 0, count = 0;
    long long now = 0;
};
