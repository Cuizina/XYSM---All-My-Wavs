#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <vector>

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

// Glides to a target so moving a control never clicks.
struct Glide
{
    void prepare (double rate, double seconds = 0.02) { k = 1.0f - (float) std::exp (-1.0 / (rate * seconds)); }
    void snap() { value = target; }
    float next() { value += (target - value) * k; if (std::abs (target - value) < 1.0e-6f) value = target; return value; }
    bool settledAt (float v) const { return value == v && target == v; }
    float value = 0, target = 0, k = 1;
};

// The low end of a sound: all of it minus a two-pole high-pass, so that taking it away
// leaves only the high-passed sound, with no leftovers from phase shift.
struct LowEnd
{
    void prepare (double rate, double hz)
    {
        const double g = std::tan (3.141592653589793 * hz / rate);
        a1 = (float) (1.0 / (1.0 + g * (g + 1.4142135623730951))); a2 = (float) (g * a1); a3 = (float) (g * a2);
    }
    float next (float x)
    {
        const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
        return 1.4142135f * v1 + v2;
    }
    void reset() { s1 = s2 = 0; }
    float a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
};

// Rises at once, holds for half a wave of the lowest bass, then falls slowly. Steady over a held note.
struct Peak
{
    void prepare (double rate, double seconds) { k = (float) std::exp (-1.0 / (rate * seconds)); hold = (int) (rate * 0.016); }
    float next (float x)
    {
        if (x >= value * 0.999f) { value = std::max (x, value * k); wait = hold; }
        else if (wait > 0) --wait;
        else { value *= k; if (value < 1.0e-9f) value = 0; }
        return value;
    }
    void reset() { value = 0; wait = 0; }
    float value = 0, k = 0;
    int hold = 0, wait = 0;
};
