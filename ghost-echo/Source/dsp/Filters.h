#pragma once

#include <juce_core/juce_core.h>
#include <cmath>

// RBJ cookbook biquad, transposed direct form II.
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }

    void copyCoefficients (const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }

    void setHighPass (double fs, double f, double q)
    {
        const auto [c, alpha] = prewarp (fs, f, q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + alpha, -2 * c, 1 - alpha);
    }

    void setLowPass (double fs, double f, double q)
    {
        const auto [c, alpha] = prewarp (fs, f, q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + alpha, -2 * c, 1 - alpha);
    }

    void setPeak (double fs, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const auto [c, alpha] = prewarp (fs, f, q);
        set (1 + alpha * A, -2 * c, 1 - alpha * A, 1 + alpha / A, -2 * c, 1 - alpha / A);
    }

    void setShelf (double fs, double f, double q, double gainDb, bool high)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const auto [c0, alpha] = prewarp (fs, f, q);
        const double c = high ? -c0 : c0;      // a high shelf is a mirrored low shelf
        const double s = 2.0 * std::sqrt (A) * alpha;
        const double m = high ? -1.0 : 1.0;
        set (A * ((A + 1) - (A - 1) * c + s),
             m * 2 * A * ((A - 1) - (A + 1) * c),
             A * ((A + 1) - (A - 1) * c - s),
             (A + 1) + (A - 1) * c + s,
             m * -2 * ((A - 1) + (A + 1) * c),
             (A + 1) + (A - 1) * c - s);
    }

private:
    struct Warp { double c, alpha; };
    static Warp prewarp (double fs, double f, double q)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * juce::jmin (f, 0.45 * fs) / fs;
        return { std::cos (w), std::sin (w) / (2.0 * q) };
    }

    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2)
    {
        b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0; a1 = na1 / na0; a2 = na2 / na0;
    }
};
