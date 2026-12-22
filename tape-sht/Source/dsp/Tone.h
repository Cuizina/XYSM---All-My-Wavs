#pragma once

#include "Filters.h"

// The clean tone shaping of a tape machine.
//
// Warm brings the "head bump": a little extra weight around 75 Hz. It is plain
// EQ, so the lows get fuller without being saturated.
//
// Color: one gentle tilt. -1 is dark (soft top, fuller lows), +1 is bright
// (open top, leaner lows), 0 changes nothing at all. Dark leans on the
// low mids like a slow tape speed, bright adds presence like a fast one.
class Tone
{
public:
    void prepare (double sampleRate) { sr = sampleRate; now = target; warmNow = warmTarget; update(); reset(); }
    void reset() { for (int ch = 0; ch < 2; ++ch) { low[ch].reset(); high[ch].reset(); mid[ch].reset(); bump[ch].reset(); } }
    void setAmount (float color, float warm) { target = color; warmTarget = warm; }

    void process (float* const* chans, int numSamples)
    {
        constexpr int chunk = 32;
        for (int start = 0; start < numSamples; start += chunk)
        {
            const int n = juce::jmin (chunk, numSamples - start);
            if (now != target || warmNow != warmTarget)
            {
                const float glide = (float) (1.0 - std::exp (-n / (0.02 * sr)));
                now += glide * (target - now);
                warmNow += glide * (warmTarget - warmNow);
                if (std::abs (now - target) < 1.0e-4f) now = target;
                if (std::abs (warmNow - warmTarget) < 1.0e-4f) warmNow = warmTarget;
                update();
            }
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* d = chans[ch] + start;
                for (int i = 0; i < n; ++i)
                    d[i] = bump[ch].process (mid[ch].process (high[ch].process (low[ch].process (d[i]))));
            }
        }
    }

private:
    void update()
    {
        const double a = now;
        const double highDb = a > 0 ? 7.0 * a : 11.0 * a;
        const double lowDb  = -2.5 * a;
        for (int ch = 0; ch < 2; ++ch)
        {
            low[ch].setShelf (sr, 260.0, 0.6, lowDb, false);
            high[ch].setShelf (sr, 3200.0, 0.55, highDb, true);
            mid[ch].setPeak (sr, a > 0 ? 4200.0 : 380.0, 0.7, a > 0 ? 1.5 * a : -1.2 * a);
            bump[ch].setPeak (sr, 75.0, 0.8, 2.0 * warmNow);
        }
    }

    double sr = 44100.0;
    float now = 0, target = 0, warmNow = 0, warmTarget = 0;
    Biquad low[2], high[2], mid[2], bump[2];
};
