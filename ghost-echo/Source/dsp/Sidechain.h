#pragma once

#include <juce_core/juce_core.h>
#include <cmath>

// Sidechain: turns the wet down while the dry is sounding and lets it swell back in
// the gaps. It only listens to the dry; the dry itself is never changed.
//
// It cares about whether something is playing, not how loud the track is: from about
// -28 dB up the dip is complete, and under -48 dB it is gone.
class Sidechain
{
public:
    void prepare (double sampleRate)
    {
        auto rate = [] (double steps) { return (float) (1.0 - std::exp (-1.0 / steps)); };
        const double fs = sampleRate;
        peakUp   = rate (0.001 * fs);
        peakDown = rate (0.050 * fs);
        dipIn    = rate (0.012 * fs / controlStep);
        swellOut = rate (0.220 * fs / controlStep);
        glide    = rate (0.040 * fs / controlStep);
        reset();
    }

    void reset()
    {
        peak = active = 0.0f;
        amount = target;
        gain = 1.0f;
        slope = 0.0f;
        count = 0;
    }

    void setAmount (float a) { target = a; }

    // Feed the dry; returns the gain for the wet. Exactly 1 when switched off.
    float next (float left, float right)
    {
        const float size = juce::jmax (std::abs (left), std::abs (right));
        peak += (size > peak ? peakUp : peakDown) * (size - peak);

        if (--count <= 0)
        {
            count = controlStep;
            const float db = 20.0f * std::log10 (peak + 1.0e-6f);
            const float t = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 20.0f), sounding = t * t * (3.0f - 2.0f * t);
            active += (sounding > active ? dipIn : swellOut) * (sounding - active);
            amount += glide * (target - amount);
            if (target == 0.0f && amount < 1.0e-3f)
                amount = 0.0f;
            const float goal = amount == 0.0f ? 1.0f : std::pow (10.0f, -deepest * amount * active * 0.05f);
            if (goal == 1.0f && std::abs (gain - 1.0f) < 1.0e-4f)
            {
                gain = 1.0f;
                slope = 0.0f;
            }
            else
                slope = (goal - gain) / (float) controlStep;
        }
        return gain += slope;
    }

private:
    static constexpr int controlStep = 16;
    static constexpr float deepest = 26.0f;      // dB, slider all the way right

    float peakUp = 0, peakDown = 0, dipIn = 0, swellOut = 0, glide = 0;
    float peak = 0, active = 0, amount = 0, target = 0, gain = 1, slope = 0;
    int count = 0;
};
