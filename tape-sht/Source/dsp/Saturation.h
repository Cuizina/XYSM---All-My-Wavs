#pragma once

#include <juce_dsp/juce_dsp.h>
#include "Filters.h"
#include <array>
#include <memory>
#include <vector>

// Everything that distorts: Warm and Rust, plus a light touch from Color.
// Wobble and Aggression never come through here.
//
// Nothing under 150 Hz is saturated. The sound is high-passed on the way in, and
// only what the saturation *changed* is added back to the untouched original:
//
//     out = original + highpass (saturate (highs) - highs)
//
// so the lows go straight through, and with the knobs at zero the output is the
// input, sample for sample. The curves run at 4x oversampling and are smooth
// everywhere: no corners, no hard clipping.
class Saturation
{
public:
    static constexpr double bypassBelowHz = 150.0;

    struct Amounts { float warm = 0, rust = 0, color = 0; };

    void prepare (double sampleRate, int maxBlockSize)
    {
        sr = sampleRate;
        maxBlock = maxBlockSize;
        oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
            2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        oversampler->initProcessing ((size_t) maxBlockSize);
        latency = juce::roundToInt (oversampler->getLatencyInSamples());

        highs.setSize (2, maxBlockSize);
        compGain.assign ((size_t) maxBlockSize + 1, 1.0f);
        delay.setSize (2, juce::jmax (1, latency));

        // Steep on the way in (8th-order Butterworth), gentle on the way out.
        static constexpr double q[splitStages] = { 0.5098, 0.6013, 0.9000, 2.5629 };
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int i = 0; i < splitStages; ++i)
                split[ch][i].setHighPass (sr, bypassBelowHz * 1.1, q[i]);
            tidy[ch].setHighPass (sr, bypassBelowHz, 0.7071);
        }

        const double osRate = sr * 4.0;
        for (int ch = 0; ch < 2; ++ch)
            rustPush[ch].setPeak (osRate, 1500.0, 0.7, 6.0);
        warmSoftCoeff = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 8000.0 / osRate));
        gritCoeff     = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 2500.0 / osRate));

        envAttack  = (float) (1.0 - std::exp (-1.0 / (0.012 * sr)));
        envRelease = (float) (1.0 - std::exp (-1.0 / (0.140 * sr)));

        buildLevelTables();
        reset();
    }

    void reset()
    {
        if (oversampler) oversampler->reset();
        delay.clear();
        delayPos = 0;
        for (int ch = 0; ch < 2; ++ch)
        {
            for (auto& f : split[ch]) f.reset();
            tidy[ch].reset();
        }
        resetWetFilters();
        env = 0.0f;
        lastComp = 1.0f;
        now = target = {};
        wetWasRunning = false;
    }

    void setAmounts (const Amounts& a) { target = a; }
    void snapToTarget()                { now = target; }
    int getLatencySamples() const      { return latency; }

    void process (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        jassert (numSamples <= maxBlock);

        const Amounts from = now;
        // Glide to new knob positions over about 30 ms.
        const float glide = (float) (1.0 - std::exp (-numSamples / (0.012 * sr)));
        auto step = [glide] (float& v, float t) { v += glide * (t - v); if (std::abs (t - v) < 1.0e-4f) v = t; };
        step (now.warm, target.warm); step (now.rust, target.rust); step (now.color, target.color);

        // The split keeps running so it is always settled when a knob comes up.
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* in = buffer.getReadPointer (ch);
            auto* h = highs.getWritePointer (ch);
            for (int n = 0; n < numSamples; ++n)
            {
                float v = in[n];
                for (auto& f : split[ch]) v = f.process (v);
                h[n] = v;
            }
        }

        delayDry (buffer, numSamples);

        const bool active = from.warm + from.rust + from.color + now.warm + now.rust + now.color > 0.0f;
        if (! active)
        {
            wetWasRunning = false;      // saves nearly all of the CPU at zero
            return;
        }
        if (! wetWasRunning)
        {
            oversampler->reset();
            resetWetFilters();
            for (auto& f : tidy) f.reset();
            wetWasRunning = true;
        }

        runCompressor (numSamples, from.warm, now.warm);

        juce::dsp::AudioBlock<float> block (highs.getArrayOfWritePointers(), 2, (size_t) numSamples);
        auto up = oversampler->processSamplesUp (block);
        const int upN = (int) up.getNumSamples();

        // Knob positions move linearly across the block, in short steps.
        constexpr int chunk = 32;
        for (int start = 0; start < upN; start += chunk)
        {
            const int n = juce::jmin (chunk, upN - start);
            const float t = (float) (start + n) / (float) upN;
            const Amounts a { from.warm  + t * (now.warm  - from.warm),
                              from.rust  + t * (now.rust  - from.rust),
                              from.color + t * (now.color - from.color) };
            shapeChunk (up, start, n, a);
        }

        oversampler->processSamplesDown (block);

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* wet = highs.getReadPointer (ch);
            auto* d = buffer.getWritePointer (ch);
            for (int n = 0; n < numSamples; ++n)
                d[n] += tidy[ch].process (wet[n]);
        }
    }

private:
    // ---- Curves -------------------------------------------------------------
    // Each is scaled to slope 1 at the origin, and becomes a straight line as
    // its gain k goes to zero, so knobs fade in with no step.

    // Velvet: slow round shoulder, a little lopsided for even harmonics.
    struct Velvet
    {
        float k, bias, offset, scale;
        Velvet (float gain, float b) : k (juce::jmax (gain, 1.0e-3f)), bias (b)
        {
            const float q = 1.0f + b * b;
            offset = b / std::sqrt (q);
            scale = q * std::sqrt (q) / k;
        }
        float operator() (float x) const
        {
            const float u = k * x + bias;
            return (u / std::sqrt (1.0f + u * u) - offset) * scale;
        }
    };

    // Rust: holds on longer, then folds over faster. Grittier, still no corner.
    struct Corroded
    {
        float k, bias, offset, scale;
        Corroded (float gain, float b) : k (juce::jmax (gain, 1.0e-3f)), bias (b)
        {
            offset = curve (b);
            const float b4 = b * b * b * b;
            scale = std::pow (1.0f + b4, 1.25f) / k;
        }
        static float curve (float u) { const float s = u * u; return u / std::sqrt (std::sqrt (1.0f + s * s)); }
        float operator() (float x) const { return (curve (k * x + bias) - offset) * scale; }
    };

    static Velvet   warmCurve  (float a) { return { 6.5f * a * std::sqrt (a), 0.30f * a }; }
    static Velvet   colorCurve (float a) { return { 0.9f * a, 0.0f }; }
    static Corroded rustCurve  (float a) { return { 18.0f * a * std::sqrt (a), 0.35f * a }; }

    // Warm's compressor: smooth knee, up to 2:1.
    static float compressorGain (float envSquared, float a)
    {
        constexpr float threshold = 0.05f;   // about -26 dBFS
        return std::pow (1.0f + envSquared / (threshold * threshold), -0.25f * a);
    }

    // ---- Loudness matching --------------------------------------------------
    // Sends a noise signal at a normal mixing level through each curve and stores
    // the gain that brings it back to where it started.
    static constexpr int tableSize = 33;
    using Table = std::array<float, tableSize>;

    void buildLevelTables()
    {
        constexpr float nominal = 0.1f;      // -20 dBFS RMS above 150 Hz
        std::vector<float> noise (4096);
        juce::Random rng (7);
        for (auto& v : noise)
        {
            float s = 0;
            for (int i = 0; i < 6; ++i) s += rng.nextFloat() - 0.5f;
            v = nominal * s * 1.41421f;
        }

        auto match = [&noise] (auto&& curve)
        {
            double in = 0, out = 0, mean = 0;
            for (float v : noise) mean += curve (v);
            mean /= (double) noise.size();
            for (float v : noise) { const double o = curve (v) - mean; in += v * v; out += o * o; }
            return (float) std::sqrt (in / out);
        };

        for (int i = 0; i < tableSize; ++i)
        {
            const float a = (float) i / (float) (tableSize - 1);
            const float comp = compressorGain (nominal * nominal, a);
            const auto w = warmCurve (a);
            warmLevel[(size_t) i]  = match ([&] (float x) { return w (comp * x); });
            colorLevel[(size_t) i] = match (colorCurve (a));
            rustLevel[(size_t) i]  = match (rustCurve (a));
        }
    }

    static float lookUp (const Table& t, float a)
    {
        const float pos = juce::jlimit (0.0f, 1.0f, a) * (float) (tableSize - 1);
        const int i = juce::jmin (tableSize - 2, (int) pos);
        return t[(size_t) i] + (pos - (float) i) * (t[(size_t) i + 1] - t[(size_t) i]);
    }

    // ---- Processing ---------------------------------------------------------
    void delayDry (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        if (latency == 0)
            return;
        int pos = delayPos;
        for (int ch = 0; ch < 2; ++ch)
        {
            pos = delayPos;
            auto* d = buffer.getWritePointer (ch);
            auto* line = delay.getWritePointer (ch);
            for (int n = 0; n < numSamples; ++n)
            {
                std::swap (d[n], line[pos]);
                if (++pos == latency) pos = 0;
            }
        }
        delayPos = pos;
    }

    void runCompressor (int numSamples, float from, float to)
    {
        compGain[0] = lastComp;
        const auto* l = highs.getReadPointer (0);
        const auto* r = highs.getReadPointer (1);
        for (int n = 0; n < numSamples; ++n)
        {
            // Both sides share one gain so the stereo picture stays put.
            const float p = 0.5f * (l[n] * l[n] + r[n] * r[n]);
            env += (p > env ? envAttack : envRelease) * (p - env);
            const float a = from + (to - from) * (float) (n + 1) / (float) numSamples;
            compGain[(size_t) n + 1] = a > 0.0f ? compressorGain (env, a) : 1.0f;
        }
        lastComp = compGain[(size_t) numSamples];
    }

    void shapeChunk (juce::dsp::AudioBlock<float>& up, int start, int n, const Amounts& a)
    {
        const auto warm  = warmCurve (a.warm);
        const auto color = colorCurve (a.color);
        const auto rust  = rustCurve (a.rust);
        const float colorOut = lookUp (colorLevel, a.color);
        const float warmOut  = lookUp (warmLevel, a.warm);
        const float rustOut  = lookUp (rustLevel, a.rust);
        const bool rusty = a.rust > 0.0f;

        // Rust's extras fade in over the first part of the knob.
        const float rustMix = juce::jmin (1.0f, a.rust * 5.0f);
        const float warmSoft = 0.5f * a.warm;
        const float grit = 0.35f * a.rust * a.rust;
        if (rusty)
        {
            // Worn tape loses its top end: 18 kHz down to 6.5 kHz.
            Biquad worn;
            worn.setLowPass (sr * 4.0, 18000.0 * std::pow (6500.0 / 18000.0, (double) a.rust), 0.62);
            for (auto& f : rustWorn) f.copyCoefficients (worn);
        }

        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = up.getChannelPointer ((size_t) ch) + start;
            for (int i = 0; i < n; ++i)
            {
                const float x = d[i];

                const int base = (start + i) >> 2;
                const float frac = 0.25f * (float) (((start + i) & 3) + 1);
                const float c = compGain[(size_t) base] + frac * (compGain[(size_t) base + 1] - compGain[(size_t) base]);

                float y = color (x) * colorOut;
                y = warm (y * c) * warmOut;
                softState[ch] += warmSoftCoeff * (y - softState[ch]);
                y += warmSoft * (softState[ch] - y);

                if (rusty)
                {
                    // Flaking oxide: the signal's own gain crackles. Silence stays silent.
                    noiseState[ch] += gritCoeff * ((rng.nextFloat() - 0.5f) - noiseState[ch]);
                    float z = rustPush[ch].process (y) * (1.0f + grit * 4.0f * noiseState[ch]);
                    z = rustWorn[ch].process (rust (z) * rustOut);
                    // A worn cassette's level sags now and then, more so near the top.
                    if ((i & 15) == 0 && ch == 0) moveSag (a.rust);
                    z *= sag;
                    y += rustMix * (z - y);
                }

                d[i] = y - x;       // only the change goes back
            }
        }
    }

    void moveSag (float rust)
    {
        // Called every 16 oversampled samples: slow random dips, up to about -4 dB.
        if (--sagHold <= 0)
        {
            sagHold = (int) (sr * 4.0 / 16.0 * (0.05 + 0.12 * rng.nextFloat()));
            const float dip = juce::jmax (0.0f, rng.nextFloat() - 0.45f) / 0.55f;
            sagGoal = 1.0f - 0.38f * rust * rust * dip;
        }
        const float c = (float) (1.0 - std::exp (-16.0 / (0.030 * sr * 4.0)));
        sagStage += c * (sagGoal - sagStage);
        sag += c * (sagStage - sag);
    }

    void resetWetFilters()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            rustPush[ch].reset(); rustWorn[ch].reset();
            softState[ch] = noiseState[ch] = 0.0f;
        }
        sag = sagStage = sagGoal = 1.0f;
        sagHold = 0;
    }

    double sr = 44100.0;
    int maxBlock = 0, latency = 0;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    juce::AudioBuffer<float> highs, delay;
    int delayPos = 0;
    static constexpr int splitStages = 4;
    Biquad split[2][splitStages], tidy[2], rustPush[2], rustWorn[2];
    float softState[2] {}, noiseState[2] {};
    float warmSoftCoeff = 0, gritCoeff = 0;
    std::vector<float> compGain;
    float env = 0, envAttack = 0, envRelease = 0, lastComp = 1.0f;
    Table warmLevel {}, colorLevel {}, rustLevel {};
    Amounts now, target;
    float sag = 1.0f, sagStage = 1.0f, sagGoal = 1.0f;
    int sagHold = 0;
    bool wetWasRunning = false;
    juce::Random rng { 1977 };
};
