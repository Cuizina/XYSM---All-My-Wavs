#pragma once

#include <cmath>

// A knob value that glides instead of jumping. Lands exactly on its target.
struct Smooth
{
    void prepare (double sampleRate, double seconds = 0.03) { step = (float) (1.0 - std::exp (-1.0 / (seconds * sampleRate))); }
    void snap() { value = target; }

    float next()
    {
        const float gap = target - value;
        value = std::abs (gap) < 1.0e-5f ? target : value + step * gap;
        return value;
    }

    bool isZero() const { return value == 0.0f && target == 0.0f; }

    float value = 0.0f, target = 0.0f, step = 0.01f;
};
