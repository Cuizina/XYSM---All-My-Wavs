#pragma once
#include "Basics.h"

// Shaves peaks at the ceiling, from a wide soft knee to a hard edge.
//
// It only ever shapes the wave and never rides the level, unless `protect` is on. Short spikes
// are simply cut, which the ear hardly notices. A long bass wave is cut for milliseconds at a
// time, which is what crackles, so with `protect` on, bass that is well over the ceiling on its
// own turns everything down smoothly first. Everything, because turning down only the bass would
// thin out the mix. What is left still gets clipped.
struct Clip
{
    void prepare (double rate)
    {
        for (auto& l : low) l.prepare (rate, 140.0);
        bass.prepare (rate, 0.015);
        for (auto* g : { &gain, &ceiling, &hard, &on }) g->prepare (rate);
        bassGain.prepare (rate, 0.003);
    }
    void reset()
    {
        for (auto& l : low) l.reset();
        for (auto* g : { &gain, &ceiling, &hard, &on }) g->snap();
        bass.reset(); bassGain.target = 1; bassGain.snap(); tick = 0;
    }

    static float shape (float x, float knee)     // knee: where bending starts, below 1
    {
        const float a = std::abs (x);
        if (a <= knee) return x;
        if (a >= 2.0f - knee) return x < 0 ? -1.0f : 1.0f;
        const float d = a - knee, y = a - d * d / (4.0f * (1.0f - knee));
        return x < 0 ? -y : y;
    }

    void process (float* x, int channels, float* before)
    {
        const float g = gain.next(), c = ceiling.next(), w = on.next(), knee = 0.3f + 0.6999f * hard.next();
        float u[2], most = 0;
        for (int i = 0; i < channels; ++i)
        {
            u[i] = x[i] * g / c;
            most = std::max (most, std::abs (low[i].next (u[i])));
        }
        const float b = bass.next (most);
        if ((tick++ & 15) == 0)
            bassGain.target = protect && b > 1.1f ? 1.1f / b : 1.0f;
        const float ease = bassGain.next();
        for (int i = 0; i < channels; ++i)
        {
            before[i] = x[i] + w * (x[i] * g - x[i]);
            x[i] += w * (c * shape (u[i] * ease, knee) - x[i]);
        }
    }

    Glide gain, ceiling, hard, on, bassGain;
    LowEnd low[2];
    Peak bass;
    unsigned tick = 0;
    bool protect = false;
};
