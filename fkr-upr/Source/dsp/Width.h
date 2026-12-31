#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <vector>

// Width: mid/side widener in the spirit of a stereo imager.
//  - The side signal above ~160 Hz is turned up (bass stays centred).
//  - A delayed, high-passed copy of the mid is added to the side only
//    ("stereoize"), which widens even mono sources.
// Everything added lives in the side channel, and the side cancels when
// L and R are summed, so the mono sum is exactly the same at any setting.
class Width
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        amount.reset (sampleRate, 0.05);
        const int size = juce::nextPowerOfTwo ((int) (0.03f * sr) + 4);
        delay.assign ((size_t) size, 0.0f);
        mask = size - 1;
        delaySamples = (int) std::round (0.012f * sr);
        sideLpCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 160.0f / sr);
        midHpCoeff  = std::exp (-juce::MathConstants<float>::twoPi * 350.0f / sr);
        reset();
    }

    void reset()
    {
        std::fill (delay.begin(), delay.end(), 0.0f);
        writePos = 0;
        sideLow = midHp = midHpIn = 0.0f;
    }

    void setAmount (float a) { amount.setTargetValue (a); }

    void process (float* left, float* right, int numSamples)
    {
        for (int n = 0; n < numSamples; ++n)
        {
            const float a = amount.getNextValue();
            const float m = 0.5f * (left[n] + right[n]);
            const float s = 0.5f * (left[n] - right[n]);

            sideLow += sideLpCoeff * (s - sideLow);
            const float sideHigh = s - sideLow;

            midHp = midHpCoeff * (midHp + m - midHpIn);
            midHpIn = m;
            delay[(size_t) writePos] = midHp;
            const float decor = delay[(size_t) ((writePos - delaySamples) & mask)];
            writePos = (writePos + 1) & mask;

            const float sOut = sideLow + sideHigh * (1.0f + 1.6f * a) + decor * 0.4f * a;

            left[n]  = m + sOut;
            right[n] = m - sOut;
        }
    }

private:
    float sr = 44100.0f;
    juce::SmoothedValue<float> amount;
    std::vector<float> delay;
    int mask = 0, writePos = 0, delaySamples = 0;
    float sideLpCoeff = 0, midHpCoeff = 0;
    float sideLow = 0, midHp = 0, midHpIn = 0;
};
