#pragma once

#include <juce_core/juce_core.h>
#include <vector>

// A ring of samples. at (1) is the last sample pushed.
struct DelayLine
{
    void prepare (int longest)
    {
        data.assign ((size_t) juce::nextPowerOfTwo (longest + 8), 0.0f);
        mask = (int) data.size() - 1;
        write = 0;
    }

    void clear() { std::fill (data.begin(), data.end(), 0.0f); }
    void push (float x) { data[(size_t) write] = x; write = (write + 1) & mask; }
    float at (int samplesAgo) const { return data[(size_t) ((write - samplesAgo) & mask)]; }

    // Four-point curve through the samples around a moving read position (2 or more).
    float read (float samplesAgo) const
    {
        const int whole = (int) samplesAgo;
        const float f = samplesAgo - (float) whole;
        const float a = at (whole - 1), b = at (whole), c = at (whole + 1), d = at (whole + 2);
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }

    std::vector<float> data;
    int mask = 0, write = 0;
};
