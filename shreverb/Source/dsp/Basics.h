#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Small tools the three reverbs share. No JUCE in this folder, so the sound can be tested on its own.
namespace dsp
{
constexpr double pi = 3.14159265358979323846;
inline float rate (double seconds, double fs) { return (float) (1.0 - std::exp (-1.0 / std::max (1.0, seconds * fs))); }
inline float gain (float dB) { return std::pow (10.0f, dB * 0.05f); }
inline float clamp (float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// A value that glides to where it's going.
struct Glide
{
    void prepare (double fs, double seconds = 0.03) { k = rate (seconds, fs); }
    void snap() { now = target; }
    float next() { return now += k * (target - now); }
    float now = 0, target = 0, k = 1;
};

struct Random
{
    float next() { s = s * 1664525u + 1013904223u; return (float) (s >> 8) * (1.0f / 16777216.0f); }     // 0 to 1
    uint32_t s = 12345;
};

struct Biquad
{
    void reset() { a = b = 0; }
    float process (float x) { const float y = b0 * x + a; a = b1 * x - a1 * y + b; b = b2 * x - a2 * y; return y; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2) { b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0); }
    void highPass (double fs, double f, double q) { const double w = turn (fs, f), c = std::cos (w), s = std::sin (w) / (2 * q); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + s, -2 * c, 1 - s); }
    void lowPass (double fs, double f, double q) { const double w = turn (fs, f), c = std::cos (w), s = std::sin (w) / (2 * q); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + s, -2 * c, 1 - s); }
    void bell (double fs, double f, double q, double dB) { const double w = turn (fs, f), c = std::cos (w), s = std::sin (w) / (2 * q), A = std::pow (10.0, dB / 40); set (1 + s * A, -2 * c, 1 - s * A, 1 + s / A, -2 * c, 1 - s / A); }
    void shelf (double fs, double f, double dB, bool high)
    {
        const double w = turn (fs, f), c = std::cos (w), A = std::pow (10.0, dB / 40), s = 2 * std::sqrt (A) * std::sin (w) / (2 * 0.6), k = high ? -1 : 1;
        set (A * (A + 1 - k * (A - 1) * c + s), k * 2 * A * (A - 1 - k * (A + 1) * c), A * (A + 1 - k * (A - 1) * c - s), A + 1 + k * (A - 1) * c + s, -k * 2 * (A - 1 + k * (A + 1) * c), A + 1 + k * (A - 1) * c - s);
    }
    static double turn (double fs, double f) { return 2 * pi * std::min (f, fs * 0.47) / fs; }
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, a = 0, b = 0;
};

struct Delay
{
    void prepare (int longest) { int n = 16; while (n < longest + 8) n *= 2; data.assign ((size_t) n, 0.0f); mask = n - 1; at = 0; }
    void clear() { std::fill (data.begin(), data.end(), 0.0f); }
    void push (float x) { at = (at + 1) & mask; data[(size_t) at] = x; }
    float tap (int ago) const { return data[(size_t) ((at - ago) & mask)]; }        // 0 is the newest
    float read (float ago) const                                                    // four points, keeps the highs
    {
        const int i = (int) ago; const float t = ago - (float) i, a = tap (i - 1), b = tap (i), c = tap (i + 1), d = tap (i + 2);
        const float m = 0.5f * (c - a), n = a - 2.5f * b + 2 * c - 0.5f * d, o = 0.5f * (d - a) + 1.5f * (b - c);
        return ((o * t + n) * t + m) * t + b;
    }
    std::vector<float> data; int mask = 15, at = 0;
};

// Smears a sound in time without changing its tone.
struct Smear
{
    void prepare (int n) { length = std::max (1, n); line.prepare (length); }
    void clear() { line.clear(); }
    float process (float x, float g) { const float old = line.tap (length - 1), v = x - g * old; line.push (v); return old + g * v; }
    Delay line; int length = 1;
};
}
