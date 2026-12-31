#pragma once

#include <juce_dsp/juce_dsp.h>
#include "Filters.h"

// A small radio: the lows and highs gone, a boxy middle, squeezed hard, with a little
// grit. Left and right are treated alike and never joined, so the stereo stays as it is.
//
// mix fades from the untouched sound to the radio. filter shapes the radio only:
// 0 cuts nothing, turning it up softly cuts more and more lows, turning it down
// softly cuts more and more highs. At mix 0 the sound passes through untouched and
// this costs nothing.
class Radio
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int ch = 0; ch < 2; ++ch)
        {
            lowCut[ch].setHighPass (sr, lowHz, 1.0);
            highCut[ch].setLowPass (sr, highHz, 0.9);
            box[ch].setPeak (sr, 1400.0, 0.8, 5.0);
        }
        lowSoft  = onePole (lowHz);
        highSoft = onePole (9000.0);        // gentle, so half radio and half dry add up without a hole
        fastUp   = perSample (0.004);
        fastDown = perSample (0.090);
        slowUp   = perSample (0.150);
        slowDown = perSample (3.0);
        mix = mixTarget;
        filter = filterTarget;
        reset();
    }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            for (auto* f : { &lowCut[ch], &highCut[ch], &box[ch], &userLow[ch], &userHigh[ch] }) f->reset();
            lowState[ch] = highState[ch] = tidyState[ch] = 0.0f;
        }
        fast = slow = 0.0f;
        updateFilter();
    }

    void setAmounts (float mixAmount, float filterAmount) { mixTarget = mixAmount; filterTarget = filterAmount; }

    void process (float* const* chans, int numSamples)
    {
        if (mix <= 0.0f && mixTarget <= 0.0f)
        {
            running = false;
            return;
        }
        if (! running)
        {
            filter = filterTarget;
            reset();
            running = true;
        }

        constexpr int chunk = 32;
        for (int start = 0; start < numSamples; start += chunk)
        {
            const int n = juce::jmin (chunk, numSamples - start);
            const float glide = (float) (1.0 - std::exp (-n / (0.02 * sr)));
            const float from = mix;
            mix += glide * (mixTarget - mix);
            if (std::abs (mix - mixTarget) < 1.0e-4f) mix = mixTarget;
            if (filter != filterTarget)
            {
                filter += glide * (filterTarget - filter);
                if (std::abs (filter - filterTarget) < 1.0e-4f) filter = filterTarget;
                updateFilter();
            }

            const float lowPart = smoothUp (filter), highPart = smoothUp (-filter);
            for (int i = 0; i < n; ++i)
            {
                float v[2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    float x = chans[ch][start + i];
                    lowState[ch] += lowSoft * (x - lowState[ch]);
                    x = lowCut[ch].process (x - lowState[ch]);
                    x = highCut[ch].process (x);
                    highState[ch] += highSoft * (x - highState[ch]);
                    v[ch] = box[ch].process (highState[ch]);
                }

                // Everything is pulled towards the song's own recent level, so the radio
                // squeezes a quiet mix as much as a loud one. Both sides share the gain.
                const float power = 0.5f * (v[0] * v[0] + v[1] * v[1]);
                fast += (power > fast ? fastUp : fastDown) * (power - fast);
                slow += (power > slow ? slowUp : slowDown) * (power - slow);
                const float gain = juce::jmin (4.0f, std::sqrt (std::sqrt ((slow + quiet) / (fast + quiet))) );
                const float drive = 0.55f / std::sqrt (slow + quiet);

                // An even-power fade, so halfway is as loud as either end.
                const float m = (from + (mix - from) * (float) (i + 1) / (float) n) * juce::MathConstants<float>::halfPi;
                const float wet = makeUp * juce::dsp::FastMathApproximations::sin (m), dry = juce::dsp::FastMathApproximations::cos (m);
                for (int ch = 0; ch < 2; ++ch)
                {
                    float y = grit (v[ch] * gain * drive) / drive;
                    tidyState[ch] += highSoft * (y - tidyState[ch]);
                    y = tidyState[ch];
                    if (lowPart > 0.0f)  y += lowPart  * (userLow[ch].process (y) - y);
                    if (highPart > 0.0f) y += highPart * (userHigh[ch].process (y) - y);
                    auto& d = chans[ch][start + i];
                    d = dry * d + wet * y;
                }
            }
        }
    }

private:
    static constexpr double lowHz = 200.0, highHz = 4600.0;
    static constexpr float quiet = 1.0e-7f;              // about -70 dBFS: below this nothing is pulled up
    static constexpr float makeUp = 2.1f;               // so turning Mix up doesn't change how loud it feels

    // Smooth and a little lopsided, slope 1 at zero.
    static float grit (float x)
    {
        constexpr float bias = 0.18f, q = 1.0f + bias * bias;
        static const float offset = bias / std::sqrt (q), scale = q * std::sqrt (q);
        const float u = x + bias;
        return (u / std::sqrt (1.0f + u * u) - offset) * scale;
    }

    // Fades the cut in over the first stretch of the knob, so the middle is truly no cut.
    static float smoothUp (float amount)
    {
        const float t = juce::jlimit (0.0f, 1.0f, amount * 6.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    void updateFilter()
    {
        const double up = juce::jmax (0.0f, filter), down = juce::jmax (0.0f, -filter);
        Biquad low, high;
        low.setHighPass (sr, 120.0 * std::pow (2200.0 / 120.0, up), 0.6);
        high.setLowPass (sr, 7000.0 * std::pow (380.0 / 7000.0, down), 0.6);
        for (int ch = 0; ch < 2; ++ch)
        {
            userLow[ch].copyCoefficients (low);
            userHigh[ch].copyCoefficients (high);
        }
    }

    float perSample (double seconds) const { return (float) (1.0 - std::exp (-1.0 / (seconds * sr))); }
    float onePole (double hz) const        { return (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * juce::jmin (hz, 0.45 * sr) / sr)); }

    double sr = 44100.0;
    float mix = 0, mixTarget = 0, filter = 0, filterTarget = 0;
    Biquad lowCut[2], highCut[2], box[2], userLow[2], userHigh[2];
    float lowState[2] {}, highState[2] {}, tidyState[2] {}, lowSoft = 0, highSoft = 0;
    float fast = 0, slow = 0, fastUp = 0, fastDown = 0, slowUp = 0, slowDown = 0;
    bool running = false;
};
