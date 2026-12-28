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
//
// Gain Match takes all of it back. Then a small error is heard sooner, so the real sound is measured too,
// the way loudness meters do, and corrects what was worked out. And a moment that is far louder than anything
// in the last seconds is taken for a new part of the song: what came before it is all but forgotten.
struct Half
{
    void prepare (double rate) { step = every / (rate * 10); quick = every / (rate * 0.002); smooth.prepare (rate, 0.004); share.prepare (rate / every, 0.03); for (auto& e : ears) e.prepare (rate); reset(); }
    void reset() { before = after[0] = after[1] = heard = now = 0; smooth.target = 0; smooth.snap(); count = 0; share.snap(); heardIn = heardOut = meant = loudest = lately = clock = 0; for (auto& e : ears) e.reset(); real[0] = real[1] = 0; }
    void match (bool on) { share.target = on ? 1.0f : 0.5f; }

    // Another part of the sound is chosen: what was heard so far hardly counts any more.
    void forget (double left = 0.03) { for (auto* v : { &before, &after[0], &after[1], &heard, &heardIn, &heardOut, &meant }) *v *= left; }

    bool due() { if (++count < every) return false; count = 0; return true; }

    // Every sample of the sound without the pull and with it, one side at a time.
    void listen (int side, float without, float with)
    {
        const double a = ears[2 * side].next (without), b = ears[2 * side + 1].next (with);
        if (side == 0) real[0] = real[1] = 0;
        real[0] += a * a; real[1] += b * b;
    }

    // The power of this moment as it came in, and with the dial at 50% and at 100%.
    void measure (double in, double middle, double full, float dial)
    {
        now += (in - now) * quick;
        if (share.target == 1 && now > 4 * loudest && now * heard > 6 * before) { forget (0.002); loudest = now; }
        lately = std::max (now, lately); loudest *= 1 - step * 5;
        if ((clock += step) > 0.002) { loudest = std::max (loudest, lately); lately = 0; clock = 0; }     // 20 ms later, or a rising hit would hide itself
        const double over = heard > 0 && before > 0 ? std::max (1.0, now * heard / before / 16) : 1.0;     // from 12 dB above the rest
        const double weight = std::min (0.2 / step, over * over), keep = 1 - step * weight;
        before = before * keep + in * weight; after[0] = after[0] * keep + middle * weight; after[1] = after[1] * keep + full * weight; heard = heard * keep + weight;
        const float s = share.next();
        const auto worked = [dial] (float atHalf, float atFull) { return dial * (4 * atHalf - atFull) + dial * dial * (2 * atFull - 4 * atHalf); };
        // The same moment worked out for the dial where it is now, to hold against the real sound.
        const double here = in > 1.0e-15 ? in * std::pow (10.0, 0.1 * worked ((float) (10 * std::log10 (middle / in)), (float) (10 * std::log10 (full / in)))) : 0.0;
        meant = meant * keep + here * weight;
        heardIn = heardIn * keep + real[0] * weight; heardOut = heardOut * keep + real[1] * weight;
        if (before < 1.0e-9) return;                // nothing heard yet, or silence for a long time
        const float m = (float) (10 * std::log10 (after[0] / before)), f = (float) (10 * std::log10 (after[1] / before));
        const float louder = worked (m, f);
        const float off = heardIn > 1.0e-9 && heardOut > 1.0e-9 ? (float) (10 * std::log10 (heardOut / heardIn * before / meant)) : 0.0f;
        smooth.target = s == 0.5f ? -0.5f * std::max (0.0f, louder) : -s * std::max (-3.0f, louder + (2 * s - 1) * std::min (3.0f, std::max (-3.0f, off)));
    }
    float gain() { return dbToGain (smooth.next()); }

private:
    // Hears like a loudness meter (BS.1770): highs count for more, the deepest lows for less.
    struct Ear
    {
        void prepare (double rate) { shelf.prepare (rate, 1681.97); low.prepare (rate, 38.1); }
        void reset() { shelf.reset(); low.reset(); }
        double next (double x) { double l, b, h; shelf.next (x, l, b, h); const double y = l + 1.258721 * Filter::k * b + 1.584865 * h; low.next (y, l, b, h); return h; }
        Filter shelf, low;
    } ears[4];

    static constexpr int every = 8;                 // one sample in eight is plenty to know the power
    double before = 0, after[2] = {}, heard = 0, now = 0, step = 0, quick = 0;
    double heardIn = 0, heardOut = 0, meant = 0, loudest = 0, lately = 0, clock = 0, real[2] = {};
    Glide smooth, share { 0.5f, 0.5f };
    int count = 0;
};
