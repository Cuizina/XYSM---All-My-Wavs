#pragma once
#include "Basics.h"

// A look-ahead true-peak limiter that only ever turns the level down. It is the one from The Make
// 'Er Louderer without anything that touches the shape of the wave: no shaving, no clipping, no
// late attack. That goes for every setting from Soft to Hard. Left and right each get their own.
//
// 1. The peaks between samples are measured (8x), and the gain needed is found ahead of time.
// 2. Soft starts easing in 2 dB under the ceiling and lets go slowly. Hard waits for the ceiling
//    and lets go quicker, so more of the level comes back between hits.
// 3. It never lets go further than the bass allows. A held 808 gets one steady gain instead of
//    being let go and caught again on every cycle, which is what makes fast limiters crackle.
// 4. The gain is smoothed over exactly the look-ahead, so it is always down in time.
struct Limit
{
    static constexpr double lookahead = 0.005;

    void prepare (double sampleRate)
    {
        rate = sampleRate;
        low.prepare (rate, 75.0);
        bass.prepare (rate, 0.015);
        for (auto* g : { &ceiling, &hard, &on }) g->prepare (rate);
        ahead.prepare (rate, lookahead);
        size = 1; while (size < latency() + 2) size *= 2;
        for (auto* d : { &sound, &power }) d->assign ((size_t) size, 0.0f);
        between.prepare();
        reset();
    }

    void reset()
    {
        low.reset(); bass.reset(); ahead.reset (0);
        for (auto* g : { &ceiling, &hard, &on }) g->snap();
        for (auto* d : { &sound, &power }) std::fill (d->begin(), d->end(), 0.0f);
        between.reset(); write = 0; quick = slow = 0;
    }

    int latency() const { return Between::delay + ahead.window; }

    // Gain needed, in dB, for a peak this far over the line. The knee is never less than needed.
    static float needed (float over, float knee)
    {
        if (over >= knee * 0.5f) return over;
        if (over <= knee * -0.5f) return 0;
        const float t = over + knee * 0.5f;
        return t * t / (2 * knee);
    }

    // Returns the gain used on this sample.
    float process (float& x)
    {
        const float c = ceiling.next(), w = on.next(), h = hard.next(), knee = 4.0f * (1.0f - h);
        const float bassPeak = bass.next (std::abs (low.next (x))), line = c * 0.985f;

        sound[(size_t) write] = x; power[(size_t) write] = w;
        const float peak = between.next (x, c * 0.3125f);

        const float need = peak > line * 0.79f ? needed (gainToDb (peak / line), knee) : 0.0f;
        const float bassNeed = bassPeak > line * 0.79f ? needed (gainToDb (bassPeak / line), knee) : 0.0f;
        const float held = ahead.hold (need);

        // Lets go in 90 ms at Soft, 30 ms at Hard, down to what the bass needs and to half of what
        // the last moments needed. The slow half keeps dense parts steady.
        const float fall = 1.0f / (0.09f * std::exp (-1.1f * h) * (float) rate);
        const float floor = std::min (quick, std::max (bassNeed, 0.5f * slow));
        quick = held > quick ? held : std::max (held, quick - (quick - floor) * fall);
        slow += (held - slow) * (held > slow ? 1.0f / (0.18f * (float) rate) : 1.0f / (0.3f * (float) rate));

        const float db = ahead.smooth (quick), reduce = db > 1.0e-4f ? dbToGain (-db) : 1.0f;
        const size_t read = (size_t) ((write - latency() + size) & (size - 1));
        const float used = 1.0f + power[read] * (reduce - 1.0f);
        x = sound[read] * used;
        write = (write + 1) & (size - 1);
        return used;
    }

    Glide ceiling, hard, on;        // hard: 0 is Soft, 1 is Hard

private:
    double rate = 48000;
    LowEnd low;
    Peak bass;
    Ahead ahead;
    float quick = 0, slow = 0;
    Between between;
    std::vector<float> sound, power;
    int size = 256, write = 0;
};
