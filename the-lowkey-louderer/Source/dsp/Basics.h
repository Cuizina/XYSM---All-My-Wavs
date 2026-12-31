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
        if (x >= value * 0.999f) { value = std::max (x, value); wait = hold; }
        else if (wait > 0) --wait;
        else { value *= k; if (value < 1.0e-9f) value = 0; }
        return value;
    }
    void reset() { value = 0; wait = 0; }
    float value = 0, k = 0;
    int hold = 0, wait = 0;
};

// Looks ahead: takes the highest value of the coming moment and glides there with two moving
// averages, so the result has always arrived by the time the sound does, without a corner.
struct Ahead
{
    void prepare (double rate, double seconds)
    {
        const int half = std::max (8, (int) std::lround (rate * seconds * 0.5));
        window = 2 * half;
        heldValue.assign ((size_t) window + 4, 0.0f); heldTime.assign ((size_t) window + 4, 0);
        box1.assign ((size_t) half, 0.0); box2.assign ((size_t) half + 1, 0.0);
        reset (0);
    }
    void reset (float to)
    {
        std::fill (box1.begin(), box1.end(), (double) to); std::fill (box2.begin(), box2.end(), (double) to);
        sum1 = to * (double) box1.size(); sum2 = to * (double) box2.size(); at1 = at2 = 0; first = count = 0; now = 0;
    }
    float hold (float v)        // the highest value, held for the whole window
    {
        const int cap = (int) heldValue.size();
        while (count > 0 && heldValue[(size_t) ((first + count - 1) % cap)] <= v) --count;
        const int at = (first + count) % cap;
        heldValue[(size_t) at] = v; heldTime[(size_t) at] = now; ++count;
        while (now - heldTime[(size_t) first] > window + 1) { first = (first + 1) % cap; --count; }
        ++now;
        return heldValue[(size_t) first];
    }
    float smooth (float v)      // two moving averages in a row, together one window long
    {
        sum1 += v - box1[(size_t) at1]; box1[(size_t) at1] = v; if (++at1 == (int) box1.size()) at1 = 0;
        const double m = sum1 / (double) box1.size();
        sum2 += m - box2[(size_t) at2]; box2[(size_t) at2] = m; if (++at2 == (int) box2.size()) at2 = 0;
        return (float) std::max (0.0, sum2 / (double) box2.size());
    }
    int window = 144;

private:
    std::vector<float> heldValue;
    std::vector<long long> heldTime;
    std::vector<double> box1, box2;
    double sum1 = 0, sum2 = 0;
    int at1 = 0, at2 = 0, first = 0, count = 0;
    long long now = 0;
};

// Reads the peaks between samples (8x), which is where a converter or an MP3 would clip.
struct Between
{
    static constexpr int taps = 32, phases = 8, delay = taps / 2;

    void prepare()
    {
        history.assign (2 * taps, 0.0f); hist = 0;
        for (int p = 1; p < phases; ++p)
        {
            double sum = 0;
            for (int i = 0; i < taps; ++i)
            {
                const double t = i - (taps / 2 - 1) - p / (double) phases, pi = 3.141592653589793;
                const double u = t / (taps / 2 + 0.5), w = 0.35 + 0.65 * std::cos (pi * 0.5 * u);
                fir[p][i] = (float) (std::sin (pi * t) / (pi * t) * w); sum += fir[p][i];
            }
            for (auto& f : fir[p]) f = (float) (f / sum);
        }
    }
    void reset() { std::fill (history.begin(), history.end(), 0.0f); hist = 0; }

    // The peak around the sample that came in `delay` ago. Below `from`, only the samples themselves are looked at.
    float next (float x, float from)
    {
        history[(size_t) hist] = history[(size_t) (hist + taps)] = x;
        const float* s = history.data() + hist + 1;           // oldest first
        float peak = std::abs (s[taps / 2 - 1]), near = 0;
        for (int t = taps / 2 - 4; t < taps / 2 + 4; ++t) near = std::max (near, std::abs (s[t]));
        if (near >= from)
            for (int q = 1; q < phases; ++q)
            {
                float y = 0;
                for (int t = 0; t < taps; ++t) y += s[t] * fir[q][t];
                peak = std::max (peak, std::abs (y));
            }
        if (++hist == taps) hist = 0;
        return peak;
    }

private:
    float fir[phases][taps] = {};
    std::vector<float> history;
    int hist = 0;
};
