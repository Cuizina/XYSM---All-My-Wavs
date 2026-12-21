#pragma once

#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <memory>
#include <vector>

// Drive: two saturation stages run at 4x oversampling.
//  1. A warm, slightly lopsided "tube" stage that adds even harmonics and
//     thickens the low mids (the Little Radiator side).
//  2. A firmer clipper that comes in toward the top of the knob and pushes
//     the mids forward for grit (the Decapitator side).
// The level is compensated so turning it up adds dirt more than volume.
class Drive
{
public:
    void prepare (double sampleRate, int maxBlockSize)
    {
        sr = sampleRate;
        oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
            2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        oversampler->initProcessing ((size_t) maxBlockSize);

        amount.reset (sampleRate, 0.05);
        perSample.assign ((size_t) maxBlockSize, 0.0f);

        dcCoeff = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 12.0 / sampleRate);
        reset();
    }

    void reset()
    {
        if (oversampler) oversampler->reset();
        for (auto& b : lowShelf) b.reset();
        for (auto& b : midPush)  b.reset();
        dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0f;
        lp[0] = lp[1] = 0.0f;
        lastEqAmount = -1.0f;
    }

    void setAmount (float a) { amount.setTargetValue (a); }

    int getLatencySamples() const { return oversampler ? (int) std::round (oversampler->getLatencyInSamples()) : 0; }

    void process (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        // The chain always runs (even at 0, where it is transparent) so the
        // filters never jump in or out with a click.
        for (int n = 0; n < numSamples; ++n)
            perSample[(size_t) n] = amount.getNextValue();

        // Tone shaping before the clipper, set once per block from the current amount.
        const float eqA = perSample[(size_t) (numSamples - 1)];
        if (std::abs (eqA - lastEqAmount) > 0.002f)
        {
            lastEqAmount = eqA;
            for (auto& b : lowShelf) b.setLowShelf (sr, 160.0, 0.7, 3.5 * eqA);
            for (auto& b : midPush)  b.setPeak (sr, 1100.0, 0.8, 4.0 * eqA * eqA);
        }

        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = buffer.getWritePointer (ch);
            for (int n = 0; n < numSamples; ++n)
                d[n] = midPush[ch].process (lowShelf[ch].process (d[n]));
        }

        juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), 2, (size_t) numSamples);
        auto up = oversampler->processSamplesUp (block);
        const int factor = (int) oversampler->getOversamplingFactor();

        for (size_t ch = 0; ch < 2; ++ch)
        {
            auto* d = up.getChannelPointer (ch);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
            {
                const float a = perSample[i / (size_t) factor];
                d[i] = shape (d[i], a);
            }
        }

        oversampler->processSamplesDown (block);

        // Remove DC from the lopsided stage, then soften the fizz as drive rises.
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = buffer.getWritePointer (ch);
            for (int n = 0; n < numSamples; ++n)
            {
                const float x = d[n];
                const float y = x - dcX[ch] + dcCoeff * dcY[ch];
                dcX[ch] = x; dcY[ch] = y;

                const float a = perSample[(size_t) n];
                const float cutoff = 19000.0f - 9500.0f * a;
                const float c = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * cutoff / (float) sr);
                lp[ch] += c * (y - lp[ch]);
                d[n] = y + a * (lp[ch] - y);   // blend in the softened version as drive rises
            }
        }
    }

    // Exposed for testing.
    static float shape (float x, float a)
    {
        if (a <= 0.0f) return x;

        // Stage 1: warm tube, input gain up to +30 dB, gentle asymmetry.
        const float g1   = juce::Decibels::decibelsToGain (30.0f * a);
        const float bias = 0.18f * a;
        const float tb   = std::tanh (bias);
        const float t    = (std::tanh (g1 * x + bias) - tb) / (1.0f - tb * tb);

        // Stage 2: firmer knee that grows with the square of the amount.
        const float g2 = 1.0f + 3.5f * a * a;
        const float u  = g2 * t;
        const float h  = u / std::sqrt (std::sqrt (1.0f + u * u * u * u));

        // Level compensation, measured on -18 to -24 dBFS material so the
        // knob adds dirt (and only a dB or two of level) rather than volume.
        const float wet = h * makeupGain (a);

        // Fade in over the first part of the knob so 0 is perfectly clean.
        const float mix = juce::jmin (1.0f, a * 8.0f);
        return x + mix * (wet - x);
    }

private:
    static float makeupGain (float a)
    {
        static constexpr float points[] = { 0.0f, -4.28f, -9.33f, -14.64f, -19.17f, -21.6f, -23.4f, -24.2f, -24.8f };  // dB at a = 0, 0.125, ... 1
        const float pos = juce::jlimit (0.0f, 1.0f, a) * 8.0f;
        const int i = juce::jmin (7, (int) pos);
        const float db = points[i] + (pos - (float) i) * (points[i + 1] - points[i]);
        return juce::Decibels::decibelsToGain (db);
    }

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

        void set (double nb0, double nb1, double nb2, double na0, double na1, double na2)
        {
            b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0; a1 = na1 / na0; a2 = na2 / na0;
        }

        void setPeak (double fs, double f, double q, double gainDb)
        {
            const double A = std::pow (10.0, gainDb / 40.0);
            const double w = 2.0 * juce::MathConstants<double>::pi * f / fs;
            const double alpha = std::sin (w) / (2.0 * q);
            const double c = std::cos (w);
            set (1 + alpha * A, -2 * c, 1 - alpha * A, 1 + alpha / A, -2 * c, 1 - alpha / A);
        }

        void setLowShelf (double fs, double f, double q, double gainDb)
        {
            const double A = std::pow (10.0, gainDb / 40.0);
            const double w = 2.0 * juce::MathConstants<double>::pi * f / fs;
            const double alpha = std::sin (w) / (2.0 * q);
            const double c = std::cos (w);
            const double s = 2.0 * std::sqrt (A) * alpha;
            set (A * ((A + 1) - (A - 1) * c + s),
                 2 * A * ((A - 1) - (A + 1) * c),
                 A * ((A + 1) - (A - 1) * c - s),
                 (A + 1) + (A - 1) * c + s,
                 -2 * ((A - 1) + (A + 1) * c),
                 (A + 1) + (A - 1) * c - s);
        }
    };

    double sr = 44100.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    juce::SmoothedValue<float> amount;
    std::vector<float> perSample;
    Biquad lowShelf[2], midPush[2];
    float lastEqAmount = -1.0f;
    float dcCoeff = 0.999f, dcX[2] {}, dcY[2] {}, lp[2] {};
};
