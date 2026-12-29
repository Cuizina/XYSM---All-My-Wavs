#pragma once
#include "Basics.h"

enum Mode { dynamic, spectral };
enum Channel { stereo, mid, side };
enum Kind { bell, lowShelf, highShelf };

inline constexpr float highest = 12, lowest = -24;      // how far a band can go up and down, in dB

struct BandSettings
{
    bool used = false, on = true;
    float freq = 1000, gain = 0, range = -4, width = 1.8f, threshold = -24, attack = 20, release = 150, sharp = 0.5f;     // gain: always there. range: how far it goes from there when it is loud
    bool autoThreshold = true, autoAttack = true, autoRelease = true;
    int mode = dynamic, channel = stereo, kind = bell;
};

inline constexpr int bandCount = 6;

struct Settings
{
    BandSettings bands[bandCount];
    float input = 0, mix = 1, output = 0;
    bool difference = false;
};

// Where attack and release sit on automatic: the lower the band, the slower.
inline float usualAttack  (float hz) { return std::clamp (45.0f * std::pow (hz / 30.0f, -0.53f), 1.5f, 60.0f); }
inline float usualRelease (float hz) { return std::clamp (320.0f * std::pow (hz / 30.0f, -0.30f), 45.0f, 350.0f); }

// Width in octaves to the sharpness of a filter. Shelves only get a little steeper or gentler.
inline float widthToQ (float octaves, int kind)
{
    const float q = 1.0f / (2.0f * std::sinh (0.34657359f * octaves));
    return kind == bell ? q : std::clamp (0.94f * q, 0.4f, 1.0f);
}

// A bell or shelf whose gain can move on every sample. At 0 dB what goes in comes out, bit for bit.
struct Filter
{
    void tune (double rate, float hz, float q, int k)
    {
        g = (float) std::tan (3.141592653589793 * std::clamp ((double) hz, 10.0, rate * 0.49) / rate); damp = 1 / q; kind = k;
    }
    struct Now { float a1, a2, a3, m0, m1, m2; };
    Now at (float db) const
    {
        const float A = std::exp (db * 0.057564627f);       // half the gain
        float w = g, k = damp; Now n;
        if (kind == bell) { k = damp / A; n.m0 = 1; n.m1 = k * (A * A - 1); n.m2 = 0; }
        else
        {
            const float root = std::sqrt (A);
            if (kind == lowShelf) { w = g / root; n.m0 = 1; n.m1 = k * (A - 1); n.m2 = A * A - 1; }
            else { w = g * root; n.m0 = A * A; n.m1 = k * (1 - A) * A; n.m2 = 1 - A * A; }
        }
        n.a1 = 1 / (1 + w * (w + k)); n.a2 = w * n.a1; n.a3 = w * n.a2;
        return n;
    }
    struct Memory
    {
        float s1 = 0, s2 = 0;
        float next (const Now& n, float x)
        {
            const float v3 = x - s2, v1 = n.a1 * s1 + n.a2 * v3, v2 = s2 + n.a2 * s1 + n.a3 * v3;
            s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
            return n.m0 * x + n.m1 * v1 + n.m2 * v2;
        }
    };
    float g = 0, damp = 1;
    int kind = bell;
};

// How much a bell or shelf of this gain changes one frequency, in dB. This is what the graph draws.
inline float shapeDb (const BandSettings& b, float gain, float hz)
{
    if (gain == 0) return 0;
    const float A = std::pow (10.0f, gain / 40.0f), x = hz / b.freq, x2 = x * x, d = 1 / widthToQ (b.width, b.kind);
    float over, under;
    if (b.kind == bell) { const float u = (1 - x2) * (1 - x2), t = d * d * x2; over = u + t * A * A; under = u + t / (A * A); }
    else
    {
        const float r = d * d * A * x2;
        const float p = b.kind == lowShelf ? A - x2 : 1 - A * x2, q = b.kind == lowShelf ? 1 - A * x2 : A - x2;
        over = A * A * (p * p + r); under = q * q + r;
    }
    return 10 * std::log10 (over / under);
}

// The same as a share from 0 to 1.
inline float shapeShare (const BandSettings& b, float hz) { return shapeDb (b, -4, hz) * -0.25f; }

// What a band listens to: its own range only, with steep sides, so that bass doesn't set off the mids.
struct Ear
{
    void tune (double rate, const BandSettings& b)
    {
        kind = b.kind; const double hz = std::clamp ((double) b.freq, 10.0, rate * 0.45);
        const float q = 0.8f * widthToQ (b.width, bell);
        for (int i = 0; i < 2; ++i)
        {
            k[i] = kind == bell ? 1 / std::clamp (q, 0.35f, 8.0f) : i == 0 ? 1.8477591f : 0.76536686f;
            const float g = (float) std::tan (3.141592653589793 * hz / rate);
            a1[i] = 1 / (1 + g * (g + k[i])); a2[i] = g * a1[i]; a3[i] = g * a2[i];
        }
    }
    struct Memory { float s[4] = {}; };
    float next (Memory& m, float x) const
    {
        for (int i = 0; i < 2; ++i)
        {
            float *s1 = &m.s[i * 2], *s2 = s1 + 1;
            const float v3 = x - *s2, v1 = a1[i] * *s1 + a2[i] * v3, v2 = *s2 + a2[i] * *s1 + a3[i] * v3;
            *s1 = 2 * v1 - *s1; *s2 = 2 * v2 - *s2;
            x = kind == bell ? k[i] * v1 : kind == lowShelf ? v2 : x - k[i] * v1 - v2;
        }
        return x;
    }
    static float power (const BandSettings& b, float hz)       // how much of one frequency it hears
    {
        const float x = hz / b.freq;
        if (b.kind == bell) { const float q = std::clamp (0.8f * widthToQ (b.width, bell), 0.35f, 8.0f), u = q * (x - 1 / x), one = 1 / (1 + u * u); return one * one; }
        const float x8 = std::pow (b.kind == lowShelf ? x : 1 / x, 8.0f); return 1 / (1 + x8);
    }
    int kind = bell;
    float k[2], a1[2], a2[2], a3[2];
};
