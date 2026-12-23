#pragma once

#include <juce_core/juce_core.h>
#include <cmath>
#include "Smooth.h"

// State-variable filter: stays smooth while its frequency moves.
// low + damp * band + high always adds up to the input.
struct SweepFilter
{
    struct Out { float low, band, high; };

    Out process (float x, float g, float damp)
    {
        const float high = (x - (damp + g) * s1 - s2) / (1.0f + g * (g + damp));
        const float band = g * high + s1;
        const float low = g * band + s2;
        s1 = g * high + band;
        s2 = g * band + low;
        return { low, band, high };
    }

    float s1 = 0, s2 = 0;
};

// Color: an arch-shaped EQ that slides down (darker) or up (brighter).
//
// The middle position is matched to a reference EQ curve: gentle cuts at the bottom
// and top with a wide +3 dB in between. Both ends are always trimmed a little,
// wherever the knob is.
//
//                 low cut    boost     high cut
//   full left       32 Hz     230 Hz    1.5 kHz
//   middle          51 Hz     670 Hz    8.7 kHz
//   full right     480 Hz     2.9 kHz    17 kHz
//
// Bypassed, echoes and repeats are exact copies.
class Color
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        position.prepare (sr / controlStep, 0.04);
        on.prepare (sr);
        reset();
    }

    void reset()
    {
        for (auto& c : curve) c = {};
        for (auto& c : loop) c = {};
        position.snap();
        on.snap();
        count = 0;
    }

    void set (float knob, bool bypassed)
    {
        position.target = knob;
        on.target = bypassed ? 0.0f : 1.0f;
    }

    // Call once per sample, before the two below.
    void step()
    {
        on.next();
        if (--count > 0)
            return;
        count = controlStep;
        const float knob = position.next();
        const double lowCut = slide (knob, 32.0, 51.1, 480.0), highCut = slide (knob, 1500.0, 8700.0, 17000.0);
        lowG   = tuned (lowCut);
        boostG = tuned (slide (knob, 230.0, 670.0, 2900.0));
        highG  = tuned (highCut);
        loopLowG  = tuned (lowCut * 0.4);
        loopHighG = tuned (highCut * 2.0);
    }

    // What every echo sounds like.
    float shape (int channel, float x)
    {
        auto& c = curve[channel];
        float y = c.lowCut.process (x, lowG, 1.0f / 0.396f).high;
        y += boostDamp * (boostAmp * boostAmp - 1.0f) * c.boost.process (y, boostG, boostDamp).band;
        y = c.highCut.process (y, highG, 1.0f / 0.365f).low;
        return blend (x, y);
    }

    // What each trip round the feedback loop takes off: much milder cuts and no boost,
    // so repeats soften little by little and never build up on one note.
    float soften (int channel, float x)
    {
        auto& c = loop[channel];
        return blend (x, c.highCut.process (c.lowCut.process (x, loopLowG, 2.0f).high, loopHighG, 2.0f).low);
    }

private:
    static constexpr int controlStep = 16;
    static constexpr float boostAmp = 1.18850f;                            // +3 dB, square-rooted
    static constexpr float boostDamp = 1.0f / (0.336f * boostAmp);

    float blend (float plain, float coloured) const { return on.value == 1.0f ? coloured : plain + on.value * (coloured - plain); }

    static double slide (float knob, double left, double middle, double right)
    {
        return middle * std::pow ((knob < 0 ? left : right) / middle, (double) std::abs (knob));
    }

    float tuned (double hz) const { return (float) std::tan (juce::MathConstants<double>::pi * juce::jmin (hz, 0.45 * sr) / sr); }

    struct Curve { SweepFilter lowCut, boost, highCut; };

    double sr = 44100.0;
    Curve curve[2], loop[2];
    Smooth position, on;
    float lowG = 0, boostG = 0, highG = 1, loopLowG = 0, loopHighG = 1;
    int count = 0;
};
