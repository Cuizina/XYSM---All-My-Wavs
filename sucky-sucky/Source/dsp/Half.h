#pragma once
#include "Basics.h"

// Takes back half of the loudness the dial adds, in dB: 10 dB louder comes out as 5.
//
// How much louder the pull makes a track depends almost only on how loud the track already is
// (from under 1 dB on a loud loop to over 10 on a quiet one), so one fixed amount can't be right.
// This measures the sound before and after the pull and turns the output down slowly, which leaves
// the suck itself alone. What it adds is worked out for the dial at 50% and at 100% all the
// time, so turning the dial changes the volume at once instead of after a while.
//
// Loud moments count for the most, as they do in a loudness meter, and are remembered for a while.
// So a quiet break is not turned down as if it were the whole track. And a moment far louder than what
// came before counts many times over, or a drop after a quiet part would start too soft.
struct Half
{
    void prepare (double rate) { step = every / (rate * 10); quick = every / (rate * 0.002); smooth.prepare (rate, 0.004); reset(); }
    void reset() { before = after[0] = after[1] = heard = now = 0; smooth.target = 0; smooth.snap(); count = 0; }

    // Another part of the sound is chosen: what was heard so far hardly counts any more.
    void forget() { for (auto* v : { &before, &after[0], &after[1], &heard }) *v *= 0.03; }

    bool due() { if (++count < every) return false; count = 0; return true; }

    // The power of this moment as it came in, and with the dial at 50% and at 100%.
    void measure (double in, double middle, double full, float dial)
    {
        now += (in - now) * quick;
        const double over = heard > 0 && before > 0 ? std::max (1.0, now * heard / before / 16) : 1.0;     // from 12 dB above the rest
        const double weight = std::min (0.2 / step, over * over), keep = 1 - step * weight;
        before = before * keep + in * weight; after[0] = after[0] * keep + middle * weight; after[1] = after[1] * keep + full * weight; heard = heard * keep + weight;
        if (before < 1.0e-9) return;                // nothing heard yet, or silence for a long time
        const float m = (float) (10 * std::log10 (after[0] / before)), f = (float) (10 * std::log10 (after[1] / before));
        smooth.target = -0.5f * std::max (0.0f, dial * (4 * m - f) + dial * dial * (2 * f - 4 * m));
    }
    float gain() { return dbToGain (smooth.next()); }

private:
    static constexpr int every = 8;                 // one sample in eight is plenty to know the power
    double before = 0, after[2] = {}, heard = 0, now = 0, step = 0, quick = 0;
    Glide smooth;
    int count = 0;
};
