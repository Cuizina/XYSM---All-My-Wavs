#pragma once

#include "DelayLine.h"
#include "Filters.h"
#include "Smooth.h"

// Widener: a chorus that turns a mono echo into a stereo one.
//
// Two slowly drifting copies of the middle are added with opposite signs left and
// right. Each side hears a real chorus, and because the copies cancel when the sides
// are summed, nothing goes missing on a mono speaker. Lows stay in the centre.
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
        reset();
    }

    void reset()
    {
        line.clear();
        for (auto& f : low) f.reset();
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
            chans[0][n] = (chans[0][n] + add) * trim;
            chans[1][n] = (chans[1][n] - add) * trim;
        }
    }

private:
    static constexpr double base[2] = { 0.0078, 0.0131 }, speed[2] = { 0.53, 0.71 }, swing = 0.0021;

    double sr = 44100.0;
    DelayLine line;
    Biquad low[2];
    Smooth amount;
    double phase[2] { 0.0, 0.4 };
    float where[2] {}, move[2] {};
    int count = 0;
    bool idle = true;
};
