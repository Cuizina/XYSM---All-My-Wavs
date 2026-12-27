#pragma once

#include "Color.h"
#include "DelayLine.h"
#include "Formant.h"
#include "Smooth.h"

// The echo itself: a delay with Color on its way out, and a milder version of the same
// cuts in the feedback, so each repeat is a little softer than the one before.
// Formant works on the way out only, so it is the same for every echo.
class Echo
{
public:
    static constexpr double longestSeconds = 8.0;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& l : line) l.prepare ((int) (longestSeconds * sr) + 1);
        feedback.prepare (sr);
        color.prepare (sr);
        formant.prepare (sr);
        fadeStep = (float) (1.0 / (0.05 * sr));
        reset();
    }

    void reset()
    {
        for (auto& l : line) l.clear();
        feedback.snap();
        color.reset();
        formant.reset();
        now = wanted;
        fade = 0.0f;
    }

    // Changing the rhythm fades from one time to the other, with no pitch swoop.
    void setTime (double seconds)
    {
        while (seconds > longestSeconds)     // very slow songs: keep the rhythm, an octave faster
            seconds *= 0.5;
        wanted = juce::jmax (1, juce::roundToInt (seconds * sr));
    }

    void setFeedback (float amount) { feedback.target = 0.95f * amount; }
    void setFormant (float amount) { formant.setAmount (amount); }
    void setColor (float amount, bool bypassed) { color.set (amount, bypassed); }

    // Replaces the input with the echoes alone.
    void process (float* const* chans, int numSamples)
    {
        for (int n = 0; n < numSamples; ++n)
        {
            color.step();
            if (fade <= 0.0f && wanted != now)
            {
                next = wanted;
                fade = fadeStep;
            }

            const float fb = feedback.next();
            const float curve = fade * fade * (3.0f - 2.0f * fade);
            float out[2];
            for (int ch = 0; ch < 2; ++ch)
                out[ch] = tap (ch, curve, 0);
            const float back[2] = { out[0], out[1] };
            if (formant.isWorking())
            {
                const float ahead[2] = { tap (0, curve, formant.latency()), tap (1, curve, formant.latency()) };
                formant.process (out, ahead);
            }
            for (int ch = 0; ch < 2; ++ch)
            {
                line[ch].push (chans[ch][n] + fb * ceiling (color.soften (ch, back[ch])));
                chans[ch][n] = color.shape (ch, out[ch]);
            }

            if (fade > 0.0f && (fade += fadeStep) >= 1.0f)
            {
                now = next;
                fade = 0.0f;
            }
        }
    }

private:
    // The echo, or what it will be `early` samples from now.
    float tap (int ch, float curve, int early) const
    {
        const float y = line[ch].at (juce::jmax (1, now - early));
        return fade > 0.0f ? y + curve * (line[ch].at (juce::jmax (1, next - early)) - y) : y;
    }

    // Straight through until the repeats pile up near full scale, then rounds them off.
    static float ceiling (float x)
    {
        const float a = std::abs (x);
        if (a < 0.8f) return x;
        return std::copysign (0.8f + 0.4f * std::tanh ((a - 0.8f) / 0.4f), x);
    }

    double sr = 44100.0;
    DelayLine line[2];
    Color color;
    Formant formant;
    Smooth feedback;
    float fade = 0.0f, fadeStep = 0.001f;
    int now = 1, next = 1, wanted = 1;
};
