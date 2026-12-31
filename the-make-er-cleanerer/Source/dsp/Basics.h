#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <atomic>
#include <vector>

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float part (float v)      { return std::clamp (v, 0.0f, 1.0f); }
inline float smooth (float v)    { v = part (v); return v * v * (3 - 2 * v); }

// Glides to a target so moving a control never clicks.
struct Glide
{
    void prepare (double rate, double seconds = 0.02) { k = 1.0f - (float) std::exp (-1.0 / (rate * seconds)); }
    void snap() { value = target; }
    float next() { value += (target - value) * k; if (std::abs (target - value) < 1.0e-6f) value = target; return value; }
    bool settledAt (float v) const { return value == v && target == v; }
    float value = 0, target = 0, k = 1;
};

// Rises at once, holds for half a wave of the lowest sound it hears, then falls. Steady over a held note.
struct Peak
{
    void prepare (double rate, double hz)       // hz: the lowest sound it has to stay steady for
    {
        const double held = std::clamp (0.55 / hz, 0.0015, 0.018);
        hold = (int) (rate * held); k = (float) std::exp (-1.0 / (rate * held * 1.5));
    }
    float next (float x)
    {
        if (x >= value * 0.999f) { value = std::max (x, value); wait = hold; }
        else if (wait > 0) --wait;
        else { value *= k; if (value < 1.0e-9f) value = 0; }
        return value;
    }
    void reset() { value = 0; wait = 0; }
    float value = 0, k = 0;
    int hold = 0, wait = 0;
};
