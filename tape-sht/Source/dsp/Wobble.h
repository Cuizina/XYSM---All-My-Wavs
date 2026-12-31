#pragma once

#include <juce_core/juce_core.h>
#include <cmath>
#include <vector>

// Wobble: wow (slow drift) and flutter (fast shiver) together, by moving a very
// short delay. There is no saturation in here.
//
// It moves faster as it goes up: 50% faster at full. The pitch drift is kept to the
// same size, so faster never means more out of tune.
//
//   Mono    both sides move together
//   Stereo  the sides drift slightly apart
//   Wide    the sides drift in opposite directions
class Wobble
{
public:
    static constexpr int latency = 1;
    enum Mode { mono = 0, stereo, wide };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const int needed = (int) std::ceil (sr * 0.030) + 8;
        size = juce::nextPowerOfTwo (needed);
        for (auto& l : line) l.assign ((size_t) size, 0.0f);
        glide = (float) (1.0 - std::exp (-1.0 / (0.08 * sr)));
        for (auto& d : drift) d.prepare (sr);
        reset();
    }

    void reset()
    {
        for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
        write = 0;
        depth = depthTarget;
        mix = mixTarget;
    }

    void setAmount (float a)
    {
        // Subtle for the first half, clearly warped at the top.
        rate = 1.0f + 0.5f * a;
        depthTarget = a <= 0.0f ? 0.0f : (0.12f * a + 0.88f * a * a * std::sqrt (a)) / rate;
    }

    void setMode (int m)
    {
        static constexpr Mix mixes[] = { { 1.0f, 0.0f,  1.0f, 0.0f },
                                         { 0.95f, -0.22f, 0.95f, 0.22f },
                                         { 0.75f, 0.0f, -0.75f, 0.0f } };
        mixTarget = mixes[juce::jlimit (0, 2, m)];
    }

    void process (float* const* chans, int numSamples)
    {
        const int mask = size - 1;
        for (int n = 0; n < numSamples; ++n)
        {
            line[0][(size_t) write] = chans[0][n];
            line[1][(size_t) write] = chans[1][n];

            depth += glide * (depthTarget - depth);
            if (depthTarget == 0.0f && depth < 1.0e-4f)
                depth = 0.0f;
            glideMix();

            // One fixed sample of delay leaves room for the smooth read.
            float dl = 1.0f, dr = 1.0f;
            if (depth > 0.0f)
            {
                const float a = drift[0].next (rate), b = drift[1].next (rate);
                const float centre = maxSwing * depth;
                dl += (centre + swing * depth * (mix.la * a + mix.lb * b)) * (float) sr;
                dr += (centre + swing * depth * (mix.ra * a + mix.rb * b)) * (float) sr;
            }
            chans[0][n] = read (line[0], dl, mask);
            chans[1][n] = read (line[1], dr, mask);
            write = (write + 1) & mask;
        }
    }

private:
    struct Mix { float la, lb, ra, rb; };

    static constexpr float swing = 0.0060f;       // seconds each way at full
    static constexpr float maxSwing = 0.0085f;    // always more than the drift can reach

    // One tape's worth of drift, roughly -1..1, never quite repeating.
    struct Drift
    {
        void prepare (double sampleRate)
        {
            inc[0] = 0.55 / sampleRate; inc[1] = 1.31 / sampleRate;
            inc[2] = 6.3 / sampleRate;  inc[3] = 10.7 / sampleRate;
            slow = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 0.8 / sampleRate));
            hold = juce::jmax (1, (int) (sampleRate / 40.0));
        }

        float next (float rate)
        {
            // Sines are refreshed every 16 samples and joined by straight lines.
            if (--count <= 0)
            {
                count = 16;
                for (int i = 0; i < 4; ++i)
                {
                    phase[i] += 16.0 * rate * inc[i] * (i == 0 ? 1.0 + 0.5 * wander : 1.0);
                    phase[i] -= std::floor (phase[i]);
                }
                auto s = [this] (int i) { return (float) std::sin (juce::MathConstants<double>::twoPi * phase[i]); };
                const float goal = 0.68f * s (0) + 0.16f * s (1) + (0.024f * s (2) + 0.010f * s (3)) * (1.0f + wander);
                step = (goal - value) / 16.0f;
            }
            if (--holdCount <= 0)
            {
                holdCount = hold;
                random = rng.nextFloat() * 2.0f - 1.0f;
            }
            low1 += slow * (3.0f * random - low1);
            low2 += slow * (low1 - low2);
            wander = juce::jlimit (-1.0f, 1.0f, low2);
            value += step;
            return value + 0.25f * wander;
        }

        double phase[4] { 0.0, 0.3, 0.1, 0.7 }, inc[4] {};
        float slow = 0, value = 0, step = 0, random = 0, low1 = 0, low2 = 0, wander = 0;
        int count = 0, hold = 1000, holdCount = 0;
        juce::Random rng { 33 };
    };

    void glideMix()
    {
        mix.la += glide * (mixTarget.la - mix.la); mix.lb += glide * (mixTarget.lb - mix.lb);
        mix.ra += glide * (mixTarget.ra - mix.ra); mix.rb += glide * (mixTarget.rb - mix.rb);
    }

    // Four-point curve through the samples around the read position.
    float read (const std::vector<float>& l, float delaySamples, int mask) const
    {
        const float d = juce::jmax (1.0f, delaySamples);
        const int whole = (int) d;
        const float f = d - (float) whole;
        auto at = [&] (int k) { return l[(size_t) ((write - whole - k + size) & mask)]; };
        const float a = at (-1), b = at (0), c = at (1), e = at (2);
        const float c1 = 0.5f * (c - a);
        const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * e;
        const float c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }

    double sr = 44100.0;
    std::vector<float> line[2];
    int size = 0, write = 0;
    float depth = 0, depthTarget = 0, rate = 1.0f, glide = 0;
    Mix mix { 1, 0, 1, 0 }, mixTarget { 1, 0, 1, 0 };
    Drift drift[2] { makeDrift (0), makeDrift (1) };

    static Drift makeDrift (int i)
    {
        Drift d;
        if (i == 1)
        {
            d.phase[0] = 0.37; d.phase[1] = 0.81; d.phase[2] = 0.55; d.phase[3] = 0.21;
            d.rng.setSeed (78);
        }
        return d;
    }
};
