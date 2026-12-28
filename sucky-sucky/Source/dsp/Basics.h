#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

// Glides to a target so moving a control never clicks.
struct Glide
{
    void prepare (double rate, double seconds = 0.02) { k = 1.0f - (float) std::exp (-1.0 / (rate * seconds)); }
    void snap() { value = target; }
    float next() { value += (target - value) * k; if (std::abs (target - value) < 1.0e-6f) value = target; return value; }
    float value = 0, target = 0, k = 1;
};

// Two poles, the smoothest kind (Butterworth). Low, middle and high part at once.
struct Filter
{
    static constexpr double k = 1.4142135623730951;
    void prepare (double rate, double hz) { const double g = std::tan (3.141592653589793 * hz / rate); a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    void reset() { s1 = s2 = 0; }
    void next (double x, double& low, double& band, double& high)
    {
        const double v3 = x - s2; band = a1 * s1 + a2 * v3; low = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * band - s1; s2 = 2 * low - s2; high = x - k * band - low;
    }
    double a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0;
};

// Splits a sound in two at one frequency, 24 dB per octave (Linkwitz-Riley). The halves add up
// to a sound with exactly the same tone, only its phase turned; turn() gives that same phase
// to a part that was split off earlier, so that all parts still add up.
struct Split
{
    void prepare (double rate, double hz) { for (auto* s : { &lowA, &lowB, &highB, &around }) s->prepare (rate, hz); }
    void reset() { for (auto* s : { &lowA, &lowB, &highB, &around }) s->reset(); }

    void split (double x, double& low, double& high)
    {
        double l, b, h, unused;
        lowA.next (x, l, b, h);
        lowB.next (l, low, b, unused);
        highB.next (h, unused, b, high);
    }
    double turn (double x) { double l, b, h; around.next (x, l, b, h); return x - 2 * Filter::k * b; }

private:
    Filter lowA, lowB, highB, around;
};

// Rises at once, holds for half a wave of the lowest note it has to follow, then falls at a steady
// number of dB per second. Holding keeps it still over a held note, so bass is not distorted.
struct Peak
{
    void prepare (double rate, double holdSeconds, double fallSeconds) { hold = (int) (rate * holdSeconds); k = (float) std::exp (-1.0 / (rate * fallSeconds)); }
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
    float next (float v) { return smooth (highest (v)); }
    int window = 144;

private:
    float highest (float v)
    {
        const int cap = (int) heldValue.size();
        while (count > 0 && heldValue[(size_t) ((first + count - 1) % cap)] <= v) --count;
        const int at = (first + count) % cap;
        heldValue[(size_t) at] = v; heldTime[(size_t) at] = now; ++count;
        while (now - heldTime[(size_t) first] > window + 1) { first = (first + 1) % cap; --count; }
        ++now;
        return heldValue[(size_t) first];
    }
    float smooth (float v)
    {
        sum1 += v - box1[(size_t) at1]; box1[(size_t) at1] = v; if (++at1 == (int) box1.size()) at1 = 0;
        const double m = sum1 / (double) box1.size();
        sum2 += m - box2[(size_t) at2]; box2[(size_t) at2] = m; if (++at2 == (int) box2.size()) at2 = 0;
        return (float) (sum2 / (double) box2.size());
    }
    std::vector<float> heldValue;
    std::vector<long long> heldTime;
    std::vector<double> box1, box2;
    double sum1 = 0, sum2 = 0;
    int at1 = 0, at2 = 0, first = 0, count = 0;
    long long now = 0;
};
