#pragma once

#include <juce_core/juce_core.h>
#include <cmath>

// Sidechain: turns the wet down while the dry is sounding and brings it back as soon as
// the dry drops. It only listens to the dry; the dry itself is never changed.
//
// It cares about whether something is playing, not how loud the track is. The dip is
// complete from about -28 dB up and gone under -48 dB. After something loud both points
// move up with it, so room sound, breaths and tails don't keep the wet down.
class Sidechain
{
public:
    void prepare (double sampleRate)
    {
        auto rate = [] (double steps) { return (float) (1.0 - std::exp (-1.0 / steps)); };
        const double fs = sampleRate;
        peakUp   = rate (0.0003 * fs);
        peakDown = rate (0.006 * fs);
        holdFor  = (int) (0.009 * fs);           // rides over the gaps between the waves of a low note
        dipIn    = rate (0.003 * fs / controlStep);
        comeBack = rate (0.010 * fs / controlStep);
        recentFall = (float) (5.0 * controlStep / fs);
        glide    = rate (0.040 * fs / controlStep);
        reset();
    }

    void reset()
    {
        peak = active = 0.0f;
        recent = -100.0f;
        held = 0;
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
        if (size >= peak * 0.7f)
            held = holdFor;
        if (size > peak)
            peak += peakUp * (size - peak);
        else if (--held <= 0)
            peak += peakDown * (size - peak);

        if (--count <= 0)
        {
            count = controlStep;
            const float db = 20.0f * std::log10 (peak + 1.0e-6f);
            recent = juce::jmax (db, recent - recentFall);
            const float full = juce::jmax (-28.0f, recent - 12.0f), none = juce::jmax (-48.0f, recent - 24.0f);
            const float t = juce::jlimit (0.0f, 1.0f, (db - none) / (full - none)), sounding = t * t * (3.0f - 2.0f * t);
            active += (sounding > active ? dipIn : comeBack) * (sounding - active);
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

    float peakUp = 0, peakDown = 0, dipIn = 0, comeBack = 0, glide = 0, recentFall = 0;
    float peak = 0, recent = -100, active = 0, amount = 0, target = 0, gain = 1, slope = 0;
    int count = 0, holdFor = 0, held = 0;
};
