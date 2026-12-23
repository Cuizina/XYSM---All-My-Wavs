#pragma once

#include "Color.h"
#include "Filters.h"
#include "Smooth.h"

// Presence: gives the echoes back their punch and body when Color takes some away.
//
//   1. Compression, which does nearly all the work: 3:1 with a soft knee, turned back
//      up afterwards. The attack is slow enough for the front of each echo to hit.
//      In the highs it only ever turns down, never up, so breath and hiss stay put.
//   2. A little rounding of the peaks. Only the part above about 200 Hz is rounded, and what
//      the rounding adds is filtered off above 1.8 kHz, so no new high end is made.
class Presence
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        amount.prepare (sr);
        auto rate = [this] (double seconds) { return (float) (1.0 - std::exp (-1.0 / (seconds * sr))); };
        attack = rate (0.012);  release = rate (0.13);
        peakUp = rate (0.003);  peakDown = rate (0.09);
        split = (float) std::tan (juce::MathConstants<double>::pi * 1800.0 / sr);
        for (auto& c : chan)
        {
            c.detector.setHighPass (sr, 120.0, 0.7);
            c.body.setHighPass (sr, 220.0, 0.7);
            c.smooth[0].setLowPass (sr, 1800.0, 0.54);
            c.smooth[1].setLowPass (sr, 1800.0, 1.31);
        }
        reset();
    }

    void reset()
    {
        amount.snap();
        level = 0.0f;
        for (auto& c : chan) c.reset();
    }

    void setAmount (float a) { amount.target = a; }

    void process (float* const* chans, int numSamples)
    {
        if (amount.isZero())
        {
            if (level != 0.0f) reset();
            return;
        }

        for (int n = 0; n < numSamples; ++n)
        {
            const float p = amount.next();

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
                const float low = c.lows.process (x, split, 2.0f).low;
                const float y = gain * low + juce::jmin (1.0f, gain) * (x - low);

                // Peaks are judged against the sound's own recent peaks, so quiet repeats
                // are rounded just as gently as loud ones.
                const float body = c.body.process (y), size = std::abs (body);
                c.peak += (size > c.peak ? peakUp : peakDown) * (size - c.peak);
                const float rounding = c.smooth[1].process (c.smooth[0].process (rounded (body, 0.7f * c.peak + 1.0e-6f) - body));

                chans[ch][n] = x + p * (y - x) + p * rounding;
            }
        }
    }

private:
    // Untouched up to the knee, then bends over smoothly.
    static float rounded (float x, float knee)
    {
        const float over = std::abs (x) - knee;
        return over <= 0.0f ? x : std::copysign (knee + 0.5f * knee * std::tanh (over / (0.5f * knee)), x);
    }

    // 3:1 above -30 dB, turned back up to about the level it came in at.
    static float gainFor (float power)
    {
        const float over = 10.0f * std::log10 (power + 1.0e-9f) + 30.0f;
        constexpr float knee = 12.0f, slope = 2.0f / 3.0f;
        float cut = 0.0f;
        if (over > knee * 0.5f)       cut = slope * over;
        else if (over > -knee * 0.5f) cut = slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
        return std::pow (10.0f, (makeUp - cut) * 0.05f);
    }

    static constexpr float makeUp = 8.0f;

    struct Channel
    {
        Biquad detector, body, smooth[2];
        SweepFilter lows;
        float peak = 0;
        void reset() { for (auto* b : { &detector, &body, &smooth[0], &smooth[1] }) b->reset(); lows = {}; peak = 0; }
    };

    double sr = 44100.0;
    Channel chan[2];
    Smooth amount;
    float attack = 0, release = 0, peakUp = 0, peakDown = 0, level = 0, gain = 1, split = 0.1f;
    int count = 0;
};
