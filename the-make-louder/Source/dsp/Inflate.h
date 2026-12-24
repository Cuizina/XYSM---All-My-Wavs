#pragma once
#include "Basics.h"

// Lifts the quiet and middle levels and leaves full-scale peaks where they are.
//
// Every sample is multiplied by 1 + amount * curve(level), where the curve is 1 at silence
// and 0 at full scale, so nothing under 0 dBFS can be pushed over it. The level of the bass
// is its smooth envelope instead of its waveform. That way a big 808 turns the lift down
// evenly instead of wobbling the vocals and hats on every cycle.
struct Inflate
{
    void prepare (double rate)
    {
        for (auto& l : low) l.prepare (rate, 140.0);
        bass.prepare (rate, 0.12);
        amount.prepare (rate); style.prepare (rate);
    }
    void reset() { for (auto& l : low) l.reset(); bass.reset(); amount.snap(); style.snap(); }

    void process (float* x, int channels)
    {
        const float a = amount.next() * 0.95f, thick = style.next();
        float lows[2] = {}, most = 0;
        for (int c = 0; c < channels; ++c) { lows[c] = low[c].next (x[c]); most = std::max (most, std::abs (lows[c])); }
        const float b = bass.next (most);
        for (int c = 0; c < channels; ++c)
        {
            const float rest = x[c] - lows[c];
            const float size = std::sqrt (rest * rest + 0.01f * b * b);       // |rest| with a rounded corner
            const float level = b * b + rest * rest + 2.0f * b * size;        // never below x squared
            if (level >= 1.0f) continue;
            const float q = 1.0f - level, clean = q * q * q, full = q * std::sqrt (q);
            x[c] *= 1.0f + a * (clean + thick * (full - clean));
        }
    }

    Glide amount, style;    // both 0..1; style 0 = clean, 1 = thick
    LowEnd low[2];
    Peak bass;
};
