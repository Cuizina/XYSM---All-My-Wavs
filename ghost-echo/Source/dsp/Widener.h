#pragma once

#include "Color.h"
#include "DelayLine.h"
#include "Filters.h"
#include "Smooth.h"

// Widener: a chorus that turns a mono echo into a stereo one.
//
// Two slowly drifting copies of the middle are added with opposite signs left and
// right. Each side hears a real chorus, and because the copies cancel when the sides
// are summed, nothing goes missing on a mono speaker. Lows stay in the centre.
//
// Turning it up also takes the weight off underneath: a smooth shelf that reaches -2 dB
// under 600 Hz with the knob all the way up.
class Widener
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        line.prepare ((int) (0.030 * sr));
        amount.prepare (sr);
        low[0].setHighPass (sr, 220.0, 0.7);
        low[1].setHighPass (sr, 220.0, 0.7);
        shelfG = (float) std::tan (juce::MathConstants<double>::pi * 850.0 / sr);       // half way down at 850 Hz, so 600 Hz gets most of it
        reset();
    }

    void reset()
    {
        line.clear();
        for (auto& f : low) f.reset();
        for (auto& f : shelf) f = {};
        amount.snap();
        idle = true;
    }

    void setAmount (float a) { amount.target = a; }

    void process (float* const* chans, int numSamples)
    {
        if (amount.isZero())
        {
            if (! idle) reset();
            return;
        }
        idle = false;

        for (int n = 0; n < numSamples; ++n)
        {
            const float a = amount.next();
            line.push (0.5f * (chans[0][n] + chans[1][n]));

            if (--count <= 0)
            {
                count = 16;
                for (int i = 0; i < 2; ++i)
                {
                    phase[i] += 16.0 * speed[i] / sr;
                    phase[i] -= std::floor (phase[i]);
                    const float goal = (float) ((base[i] + swing * std::sin (juce::MathConstants<double>::twoPi * phase[i])) * sr);
                    if (where[i] == 0.0f) where[i] = goal;
                    move[i] = (goal - where[i]) / 16.0f;
                }
            }
            where[0] += move[0];
            where[1] += move[1];

            const float side = low[0].process (line.read (where[0])) - low[1].process (line.read (where[1]));
            const float add = 0.72f * a * side, trim = 1.0f / (1.0f + 0.25f * a * a);
            const float dip = 1.0f - 0.10875f * a;          // -1 dB; the shelf uses it twice
            chans[0][n] = lighten (0, (chans[0][n] + add) * trim, dip);
            chans[1][n] = lighten (1, (chans[1][n] - add) * trim, dip);
        }
    }

private:
    float lighten (int channel, float x, float dip)
    {
        const auto f = shelf[channel].process (x, shelfG, 1.414f);
        return x + 1.414f * (dip - 1.0f) * f.band + (dip * dip - 1.0f) * f.low;
    }

    static constexpr double base[2] = { 0.0078, 0.0131 }, speed[2] = { 0.53, 0.71 }, swing = 0.0021;

    double sr = 44100.0;
    DelayLine line;
    Biquad low[2];
    SweepFilter shelf[2];
    float shelfG = 0.05f;
    Smooth amount;
    double phase[2] { 0.0, 0.4 };
    float where[2] {}, move[2] {};
    int count = 0;
    bool idle = true;
};
