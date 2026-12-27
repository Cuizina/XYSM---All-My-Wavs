#pragma once
#include "Basics.h"

// Upward compression: makes the quiet parts louder and leaves the loud parts where they are.
//
// 1. The sound is split in four ranges that add up to exactly the sound that came in. Only the
//    lift is added on top, so with no lift every sample passes through untouched, and there is
//    no phase shift from the split.
// 2. Each range is lifted by how quiet it is, half by its own level and half by the level of
//    everything together. That brings up detail under a loud bass without changing the tone
//    of the mix the way separate bands would.
// 3. The level is a held envelope, not the waveform, so no harmonics are added. The lift is gone
//    before a hit arrives, because it looks ahead, and comes back gradually after it.
//    From Soft to Hard it comes back quicker and reaches full lift sooner, so more detail comes
//    up between the hits. Nothing else changes, so Hard is denser but just as clean.
// 4. A range that is close to silence is not lifted, so hiss and room noise stay down, also while
//    something else plays.
//
// Left and right get the same lift, so the stereo picture stays put.
struct Lift
{
    static constexpr int bands = 4;
    static constexpr double lookahead = 0.008;

    void prepare (double rate)
    {
        const double split[bands - 1] = { 120, 700, 4000 };
        for (auto& side : splits) for (int b = 0; b < bands - 1; ++b) side[b].prepare (rate, split[b]);
        for (auto& side : closer) for (int b = 0; b < bands - 1; ++b) side[b].prepare (rate, split[b]);
        for (int b = 0; b <= bands; ++b) level[b].prepare (rate, fall[b]);
        sampleRate = rate; hard.prepare (rate, 0.04);
        for (auto& a : ahead) a.prepare (rate, lookahead);
        amount.prepare (rate, 0.04);
        size = 1; while (size < latency() + 2) size *= 2;
        for (auto& side : sound) for (auto& line : side) line.assign ((size_t) size, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto* filters : { &splits, &closer }) for (auto& side : *filters) for (auto& s : side) s.reset();
        for (auto& l : level) l.reset();
        for (auto& a : ahead) a.reset (1);
        for (auto& side : sound) for (auto& line : side) std::fill (line.begin(), line.end(), 0.0f);
        amount.snap(); hard.snap(); setSpeed(); write = 0;
    }

    int latency() const { return ahead[0].window; }

    // How much of the lift something gets, from how far it is under the point where "loud" starts.
    static float share (float under, float range) { return ease (under / range); }
    // Full above -60 dB, none under -76.
    static float awake (float level) { return ease ((level + 76.0f) / 16.0f); }

    // `before` gets the sound going in, lined up with x.
    void process (float* x, int channels, float* before)
    {
        // Where "loud" starts, in dB, in each range and in the whole. Music has less level higher up.
        static constexpr float loud[bands + 1] = { -2, -3, -8, -19, 0 };

        float most[bands + 1] = {};
        for (int c = 0; c < channels; ++c)
        {
            float rest = x[c];
            most[bands] = std::max (most[bands], std::abs (rest));
            sound[c][bands][(size_t) write] = rest;
            for (int b = 0; b < bands; ++b)
            {
                const float part = b < bands - 1 ? splits[c][b].next (rest) : rest;
                // The split is gentle, so a loud bass reaches the ranges above it. Their level is read without it.
                const float seen = b > 0 ? part - closer[c][b - 1].next (part) : part;
                rest -= part; most[b] = std::max (most[b], std::abs (seen));
                sound[c][b][(size_t) write] = part;
            }
        }
        if (! hard.settledAt (hard.target)) { hard.next(); setSpeed(); }
        const float range = 24.0f - 5.0f * hard.value;
        const float whole = share (loud[bands] - gainToDb (level[bands].next (most[bands])), range);
        const float db = amount.next();
        float extra[bands];
        for (int b = 0; b < bands; ++b)
        {
            const float now = gainToDb (level[b].next (most[b]));
            const float held = 1.0f - ahead[b].smooth (ahead[b].hold (1.0f - 0.5f * (share (loud[b] - now, range) + whole) * awake (now)));
            extra[b] = db > 0 ? dbToGain (db * held) - 1.0f : 0.0f;
        }
        const size_t read = (size_t) ((write - latency() + size) & (size - 1));
        for (int c = 0; c < channels; ++c)
        {
            float add = 0; for (int b = 0; b < bands; ++b) add += extra[b] * sound[c][b][read];
            before[c] = sound[c][bands][read]; x[c] = before[c] + add;
        }
        write = (write + 1) & (size - 1);
    }

    Glide amount;           // the most that anything is lifted, in dB
    Glide hard;             // 0 is Soft, 1 is Hard

private:
    static constexpr double fall[bands + 1] = { 0.26, 0.18, 0.13, 0.10, 0.18 };       // how slowly each level falls, in seconds
    // From 1.8 times as slow at Soft to 0.3 times at Hard.
    void setSpeed()
    {
        const double slow = 1.8 * std::exp (-1.8 * hard.value);
        for (int b = 0; b <= bands; ++b) level[b].k = (float) std::exp (-1.0 / (sampleRate * fall[b] * slow));
    }
    static float ease (float t) { t = std::min (1.0f, std::max (0.0f, t)); return t * t * (3 - 2 * t); }

    LowEnd splits[2][bands - 1], closer[2][bands - 1];
    Peak level[bands + 1];
    Ahead ahead[bands];
    std::vector<float> sound[2][bands + 1];
    double sampleRate = 48000;
    int size = 1, write = 0;
};
