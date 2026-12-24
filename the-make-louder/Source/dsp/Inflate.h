#pragma once
#include "Basics.h"

// Lifts the quiet and middle levels and leaves full-scale peaks where they are.
//
// Every sample is multiplied by 1 + amount * curve(level), where the curve is 1 at silence
// and 0 at full scale, so nothing under 0 dBFS can be pushed over it. The level of the bass
// is its smooth envelope instead of its waveform. That way a big 808 turns the lift down
// evenly instead of wobbling the vocals and hats on every cycle.
//
// Clean does the same with everything else too: the lift follows the level, not the waveform,
// which adds next to no harmonics. Thick follows the waveform itself, which does.
struct Inflate
{
    void prepare (double rate)
    {
        for (auto& l : low) l.prepare (rate, 140.0);
        bass.prepare (rate, 0.12); body.prepare (rate, 0.04);
        amount.prepare (rate); style.prepare (rate);
    }
    void reset() { for (auto& l : low) l.reset(); bass.reset(); body.reset(); amount.snap(); style.snap(); }

    void process (float* x, int channels)
    {
        const float a = amount.next() * 0.95f, thick = style.next();
        float lows[2] = {}, most = 0, most2 = 0;
        for (int c = 0; c < channels; ++c) { lows[c] = low[c].next (x[c]); most = std::max (most, std::abs (lows[c])); most2 = std::max (most2, std::abs (x[c] - lows[c])); }
        const float b = bass.next (most), steady = body.next (most2) * 1.001f;
        for (int c = 0; c < channels; ++c)
        {
            const float rest = x[c] - lows[c];
            const float size = std::sqrt (rest * rest + 0.01f * b * b);       // |rest| with a rounded corner
            const float wave = rest * rest + 2.0f * b * size, held = steady * (steady + 2.0f * b);
            const float level = b * b + held + thick * (wave - held);         // never below x squared
            if (level >= 1.0f) continue;
            const float q = 1.0f - level;
            x[c] *= 1.0f + a * q * std::sqrt (q);
        }
    }

    Glide amount, style;    // both 0..1; style 0 = clean, 1 = thick
    LowEnd low[2];
    Peak bass, body;
};
