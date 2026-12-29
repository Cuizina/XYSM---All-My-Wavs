#pragma once
#include "Basics.h"

enum Mode { dynamic, spectral };
enum Channel { stereo, mid, side };
enum Kind { bell, lowShelf, highShelf };

inline constexpr float highest = 16, lowest = -20;      // how far a band can go up and down, in dB

struct BandSettings
{
    bool used = false, on = true;
    float freq = 1000, gain = 0, range = -4, width = 1.8f, threshold = -24, attack = 20, release = 150, sharp = 0.5f;     // gain: always there. range: how far it goes from there when it is loud
    bool autoThreshold = true, autoAttack = true, autoRelease = true;
    int mode = dynamic, channel = stereo, kind = bell;
    bool sidechain = false;     // moves when another track gets loud, not the sound it works on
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
// A band on the sidechain has to be out of the way at once, and back before the next hit.
inline float usualRelease (float hz) { return std::clamp (320.0f * std::pow (hz / 30.0f, -0.30f), 45.0f, 350.0f); }
inline float usualAttack (const BandSettings& b) { return usualAttack (b.freq) * (b.sidechain ? 0.2f : 1.0f); }
inline float usualRelease (const BandSettings& b) { return usualRelease (b.freq) * (b.sidechain ? 0.45f : 1.0f); }

// Width in octaves to the sharpness of a filter. Shelves only get a little steeper or gentler.
inline float widthToQ (float octaves, int kind)
{
    const float q = 1.0f / (2.0f * std::sinh (0.34657359f * octaves));
    return kind == bell ? q : std::clamp (0.94f * q, 0.4f, 1.0f);
}

// A bell or shelf whose gain can move on every sample. At 0 dB what goes in comes out, bit for bit.
//
// The textbook digital version squeezes everything together near the top of the hearing range, so a wide band at 9 kHz
// comes out narrower than drawn. This one is fitted to the true curve instead (after Martin Vicanek, "Matched Second
// Order Digital Filters"): the same poles as the analog filter, and zeros that make it right at the very bottom, just
// under the middle of the band, and near the top.
struct Filter
{
    struct Now { float a1 = 0, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0; };
    static constexpr int perDb = 4, most = 48;          // the gains it works out: every quarter of a dB, up and down to 48

    void tune (double rate, float hz, float q, int k)
    {
        w0 = 6.283185307179586 * std::clamp ((double) hz, 10.0, rate * 0.49) / rate; damp = 1.0 / q; kind = k; ++version;
    }
    Now at (float db)       // blends between the two nearest gains, so it follows a moving gain smoothly
    {
        const float x = std::clamp (db, -(float) most + 0.01f, (float) most - 0.01f) * perDb; const int i = (int) std::floor (x); const float u = x - (float) i;
        const Now &a = made (i), &b = made (i + 1);
        return { a.a1 + (b.a1 - a.a1) * u, a.a2 + (b.a2 - a.a2) * u, a.a3 + (b.a3 - a.a3) * u, a.m0 + (b.m0 - a.m0) * u, a.m1 + (b.m1 - a.m1) * u, a.m2 + (b.m2 - a.m2) * u };
    }

    // The two halves of a filter: what it multiplies by and what it divides by, each as b0 + b1/z + b2/z^2.
    struct Halves { double over[3], under[3]; };
    Halves fit (double db) const            // a boost. A cut is the same boost turned upside down, so the two undo each other
    {
        const double A = std::pow (10.0, db / 40), root = std::sqrt (A), G = A * A;
        const bool round = kind == bell;
        const double wn = round ? w0 : w0 / root, z = damp * 0.5 * (round ? 1 / A : 1);     // where the poles of the analog filter sit
        const double e = std::exp (-z * wn), turn = std::sqrt (std::abs (1 - z * z)) * wn, a1 = -2 * e * (z <= 1 ? std::cos (turn) : std::cosh (turn)), a2 = e * e;
        const auto parts = [] (double w, double* p) { const double s = std::sin (w * 0.5); p[1] = s * s; p[0] = 1 - p[1]; p[2] = 4 * p[0] * p[1]; };
        const auto square = [&] (double w)      // the true curve, squared
        {
            const double x2 = w * w / (w0 * w0);
            if (round) { const double c = (1 - x2) * (1 - x2), d = damp * damp * x2; return (c + d * G) / (c + d / G); }
            const double r = damp * damp * A * x2, p = A - x2, q = 1 - A * x2; return G * (p * p + r) / (q * q + r);
        };
        const double A0 = (1 + a1 + a2) * (1 + a1 + a2), A1 = (1 - a1 + a2) * (1 - a1 + a2), A2 = -4 * a2;
        double low[3], high[3]; const double wl = 0.8 * w0, wh = 0.85 * 3.141592653589793; parts (wl, low); parts (wh, high);
        const double B0 = A0 * square (0), l = square (wl) * (low[0] * A0 + low[1] * A1 + low[2] * A2) - low[0] * B0, h = square (wh) * (high[0] * A0 + high[1] * A1 + high[2] * A2) - high[0] * B0;
        const double under = low[1] * high[2] - low[2] * high[1];
        const double B1 = std::max (0.0, (l * high[2] - low[2] * h) / under), B2 = (low[1] * h - l * high[1]) / under;
        const double r0 = std::sqrt (B0), r1 = std::sqrt (B1), W = (r0 + r1) * 0.5, b0 = 0.5 * (W + std::sqrt (std::max (0.0, W * W + B2)));
        return { { b0, 0.5 * (r0 - r1), -0.25 * B2 / b0 }, { 1, a1, a2 } };
    }

private:
    const Now& made (int i)
    {
        auto& slot = slots[(size_t) (i + most * perDb)]; if (slot.version == version) return slot.now;
        slot.version = version; slot.now = {};
        const double db = (double) i / perDb;
        // Every slot has the poles of its own filter. At 0 dB nothing of them comes through, whatever they are.
        auto f = fit (std::abs (i == 0 ? 1.0e-3 : db));
        const bool flip = kind == highShelf ? db > 0 : db < 0; const double all = kind == highShelf ? std::pow (10.0, db / 20) : 1.0;     // a high shelf is a low shelf the other way up
        if (flip) std::swap (f.over, f.under);
        const double *n = f.over, *d = f.under, scale = all / d[0]; const double b0 = n[0] * scale, b1 = n[1] * scale, b2 = n[2] * scale, a1 = d[1] / d[0], a2 = d[2] / d[0];
        const double bottom = 1 + a1 + a2, top = 1 - a1 + a2, g = std::sqrt (bottom / top), k = 2 * (1 - a2) / (top * g);
        const double one = 1 / (1 + g * (g + k)), atTop = (b0 - b1 + b2) / top, atBottom = (b0 + b1 + b2) / bottom;
        slot.now.a1 = (float) one; slot.now.a2 = (float) (g * one); slot.now.a3 = (float) (g * g * one);
        if (i != 0) { slot.now.m0 = (float) atTop; slot.now.m2 = (float) (atBottom - atTop); slot.now.m1 = (float) ((b0 - b2 - atTop * (1 - a2)) / (2 * g * one)); }
        return slot.now;
    }
    struct Slot { Now now; unsigned version = 0; };
    std::array<Slot, 2 * most * perDb + 1> slots;
    double w0 = 0, damp = 1;
    unsigned version = 0;
    int kind = bell;

public:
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
