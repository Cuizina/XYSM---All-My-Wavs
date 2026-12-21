#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "Biquad.h"
#include <array>
#include <cmath>
#include <vector>

// Layers: a small "choir" of slightly detuned, slightly late copies of the
// input, spread across the stereo field. As the amount rises the copies get
// louder and the dry signal drops a little, so the copies take over.
// The bass also comes down as it rises: a low shelf at 625 Hz (Q 1) that
// reaches -2 dB at full, matching Tommy's Channel EQ setting.
class Layers
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        windowSamples = 0.045f * sr;                     // grain length of each pitch shifter
        const int size = juce::nextPowerOfTwo ((int) (0.16f * sr) + 8);
        buffer.assign ((size_t) size, 0.0f);
        mask = size - 1;

        amount.reset (sampleRate, 0.05);

        // cents, base delay (ms), pan (-1 left .. +1 right), vibrato rate (Hz), vibrato depth (cents)
        const float spec[numVoices][5] = {
            { -11.0f,  9.0f, -0.85f, 0.23f, 3.0f },
            { +10.0f, 13.0f, +0.80f, 0.31f, 3.5f },
            {  -6.0f, 18.0f, -0.40f, 0.17f, 2.5f },
            {  +6.5f, 22.0f, +0.45f, 0.27f, 2.5f },
            { -17.0f, 27.0f, -0.65f, 0.13f, 4.0f },
            { +15.0f, 31.0f, +0.60f, 0.37f, 4.0f },
        };

        for (int i = 0; i < numVoices; ++i)
        {
            auto& v = voices[(size_t) i];
            v.cents       = spec[i][0];
            v.baseDelay   = spec[i][1] * 0.001f * sr;
            const float p = (spec[i][2] + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
            v.gainL       = std::cos (p);
            v.gainR       = std::sin (p);
            v.lfoInc      = spec[i][3] / sr;
            v.vibDepth    = spec[i][4];
            v.lfoPhase    = (float) i / (float) numVoices;
            v.grainPhase  = (float) i * 0.37f;
            v.grainPhase -= std::floor (v.grainPhase);
        }

        // Gentle band-limit on the copies so they sit behind the source.
        hpCoeff = std::exp (-2.0f * juce::MathConstants<float>::pi * 140.0f / sr);
        lpCoeff = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 8500.0f / sr);
        reset();
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writePos = 0;
        for (auto& b : bassShelf) b.reset();
        shelfAmount = -1.0f;
        hpL = hpR = hpInL = hpInR = lpL = lpR = 0.0f;
    }

    void setAmount (float a) { amount.setTargetValue (a); }

    void process (float* left, float* right, int numSamples)
    {
        const float wetNorm = 1.0f / std::sqrt ((float) numVoices) * 1.2f;

        for (int n = 0; n < numSamples; ++n)
        {
            const float inL = left[n], inR = right[n];
            buffer[(size_t) writePos] = 0.5f * (inL + inR);

            const float a = amount.getNextValue();

            if (a > 1.0e-5f)
            {
                float wetL = 0.0f, wetR = 0.0f;

                for (auto& v : voices)
                {
                    v.lfoPhase += v.lfoInc;
                    if (v.lfoPhase >= 1.0f) v.lfoPhase -= 1.0f;

                    const float cents = v.cents + v.vibDepth * std::sin (juce::MathConstants<float>::twoPi * v.lfoPhase);
                    const float ratio = std::exp2 (cents / 1200.0f);

                    v.grainPhase += (ratio - 1.0f) / windowSamples;
                    v.grainPhase -= std::floor (v.grainPhase);

                    float p2 = v.grainPhase + 0.5f;
                    if (p2 >= 1.0f) p2 -= 1.0f;

                    const float s1 = read (v.baseDelay + (1.0f - v.grainPhase) * windowSamples);
                    const float s2 = read (v.baseDelay + (1.0f - p2) * windowSamples);
                    const float g1 = std::sin (juce::MathConstants<float>::pi * v.grainPhase);
                    const float g2 = std::sin (juce::MathConstants<float>::pi * p2);
                    const float s  = s1 * g1 + s2 * g2;

                    wetL += s * v.gainL;
                    wetR += s * v.gainR;
                }

                wetL *= wetNorm;
                wetR *= wetNorm;

                // one-pole high-pass then low-pass on the copies
                hpL = hpCoeff * (hpL + wetL - hpInL); hpInL = wetL;
                hpR = hpCoeff * (hpR + wetR - hpInR); hpInR = wetR;
                lpL += lpCoeff * (hpL - lpL);
                lpR += lpCoeff * (hpR - lpR);

                const float dryGain = 1.0f - 0.4f * a;
                const float wetGain = 1.5f * a;
                left[n]  = inL * dryGain + lpL * wetGain;
                right[n] = inR * dryGain + lpR * wetGain;
            }
            else
            {
                hpL = hpR = hpInL = hpInR = lpL = lpR = 0.0f;
            }

            if (std::abs (a - shelfAmount) > 0.002f)
            {
                shelfAmount = a;
                for (auto& b : bassShelf) b.setLowShelf (sr, 625.0, 1.0, -2.0 * a);
            }
            left[n]  = bassShelf[0].process (left[n]);
            right[n] = bassShelf[1].process (right[n]);

            writePos = (writePos + 1) & mask;
        }
    }

private:
    static constexpr int numVoices = 6;

    struct Voice
    {
        float cents = 0, baseDelay = 0, gainL = 0, gainR = 0;
        float lfoInc = 0, vibDepth = 0, lfoPhase = 0, grainPhase = 0;
    };

    // Cubic (Hermite) read, delay in samples behind the write head.
    float read (float delay) const
    {
        const float pos = (float) writePos - delay;
        const float fl  = std::floor (pos);
        const float t   = pos - fl;
        const int i     = (int) fl;
        const float xm1 = buffer[(size_t) ((i - 1) & mask)];
        const float x0  = buffer[(size_t) ( i      & mask)];
        const float x1  = buffer[(size_t) ((i + 1) & mask)];
        const float x2  = buffer[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

    float sr = 44100.0f, windowSamples = 2000.0f;
    std::vector<float> buffer;
    int mask = 0, writePos = 0;
    std::array<Voice, numVoices> voices {};
    juce::SmoothedValue<float> amount;
    float hpCoeff = 0, lpCoeff = 0;
    Biquad bassShelf[2];
    float shelfAmount = -1.0f;
    float hpL = 0, hpR = 0, hpInL = 0, hpInR = 0, lpL = 0, lpR = 0;
};
