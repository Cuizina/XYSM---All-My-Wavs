#pragma once

#include "Filters.h"
#include "Smooth.h"

// Presence: gives the echoes back the punch and clarity that Color takes away.
//
//   1. Compression with a slow-ish attack, so the front of each echo still hits.
//   2. New upper harmonics, made by gently saturating the middle of the sound. A
//      treble boost can't bring back highs that were filtered out; this makes fresh
//      ones. There are more of them the darker Color is.
//   3. A small, wide lift around 2.8 kHz.
//
// The saturated band starts at 350 Hz, so the lows are never distorted, and it
// follows the level, so quiet repeats get the same clarity as loud ones.
class Presence
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        amount.prepare (sr);
        dark.prepare (sr);
        auto rate = [this] (double seconds) { return (float) (1.0 - std::exp (-1.0 / (seconds * sr))); };
        attack = rate (0.015);   release = rate (0.14);
        bandUp = rate (0.0008);  bandDown = rate (0.05);
        for (auto& c : chan)
        {
            c.detector.setHighPass (sr, 120.0, 0.7);
            c.bandLow.setHighPass (sr, 350.0, 0.7);
            c.bandHigh.setLowPass (sr, 2600.0, 0.7);
            c.newLow.setHighPass (sr, 1800.0, 0.7);
            c.newHigh.setLowPass (sr, 9000.0, 0.6);
            c.lift.setPeak (sr, 2800.0, 0.6, 3.5);
        }
        reset();
    }

    void reset()
    {
        amount.snap();
        dark.snap();
        level = 0.0f;
        for (auto& c : chan) c.reset();
    }

    // color is the Color knob, -1 (dark) to 1 (bright).
    void setAmount (float a, float color, bool colorBypassed)
    {
        amount.target = a;
        dark.target = colorBypassed ? 0.0f : juce::jlimit (0.0f, 1.0f, 0.4f - 0.6f * color);
    }

    void process (float* const* chans, int numSamples)
    {
        if (amount.isZero())
        {
            if (level != 0.0f) reset();
            return;
        }

        for (int n = 0; n < numSamples; ++n)
        {
            const float p = amount.next(), d = dark.next();

            // One gain for both sides, so the stereo picture holds still.
            const float l = chan[0].detector.process (chans[0][n]), r = chan[1].detector.process (chans[1][n]);
            const float power = 0.5f * (l * l + r * r);
            level += (power > level ? attack : release) * (power - level);
            if ((++count & 7) == 0)
                gain = gainFor (level);

            for (int ch = 0; ch < 2; ++ch)
            {
                auto& c = chan[ch];
                const float x = chans[ch][n];
                const float y = c.lift.process (x) * gain;

                const float band = c.bandHigh.process (c.bandLow.process (x));
                const float size = std::abs (band);
                c.size += (size > c.size ? bandUp : bandDown) * (size - c.size);
                const float unit = band / (c.size + 1.0e-5f);
                const float bent = std::tanh (1.6f * unit + 0.35f) - 0.3364f;      // tanh (0.35), so silence stays silent
                const float fresh = c.newHigh.process (c.newLow.process (c.size * bent));

                chans[ch][n] = x + p * (y - x) + p * (0.45f + 0.6f * d) * fresh;
            }
        }
    }

private:
    // About 2.5:1 above -30 dB, turned back up to the level it came in at.
    static float gainFor (float power)
    {
        const float over = 10.0f * std::log10 (power + 1.0e-9f) + 30.0f;
        constexpr float knee = 12.0f;
        float cut = 0.0f;
        if (over > knee * 0.5f)       cut = 0.6f * over;
        else if (over > -knee * 0.5f) cut = 0.6f * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
        return std::pow (10.0f, (makeUp - cut) * 0.05f);
    }

    static constexpr float makeUp = 5.7f;

    struct Channel
    {
        Biquad detector, bandLow, bandHigh, newLow, newHigh, lift;
        float size = 0;
        void reset() { for (auto* b : { &detector, &bandLow, &bandHigh, &newLow, &newHigh, &lift }) b->reset(); size = 0; }
    };

    double sr = 44100.0;
    Channel chan[2];
    Smooth amount, dark;
    float attack = 0, release = 0, bandUp = 0, bandDown = 0, level = 0, gain = 1;
    int count = 0;
};
