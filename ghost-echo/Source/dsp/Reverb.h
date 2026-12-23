#pragma once

#include "DelayLine.h"
#include "Filters.h"
#include "Smooth.h"

// Reverb: a 2 second hall in the spirit of vintage digital reverbs. Dense, dark and
// slowly moving, so tails shimmer instead of ringing.
//
//   Going in    nothing under 400 Hz (24 dB per octave)
//   Inside      eight delays feeding each other, all drifting; highs die sooner than mids
//   Coming out  a soft high shelf, so there is less treble without cutting it off
class Reverb
{
public:
    static constexpr double seconds = 2.0, brightSeconds = 0.85;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        amount.prepare (sr);
        for (int ch = 0; ch < 2; ++ch)
        {
            cut[ch][0].setHighPass (sr, 400.0, 0.5412);
            cut[ch][1].setHighPass (sr, 400.0, 1.3066);
            shelf[ch].setShelf (sr, 5000.0, 0.6, -6.0, true);
            early[ch].prepare ((int) (0.014 * sr) + 1);
            for (int i = 0; i < 4; ++i)
            {
                smearLength[ch][i] = juce::jmax (1, (int) (smearMs[i] * (ch == 0 ? 1.0 : 1.07) * 0.001 * sr));
                smear[ch][i].prepare (smearLength[ch][i]);
            }
        }
        for (int i = 0; i < lines; ++i)
        {
            const double t = lineMs[i] * 0.001;
            length[i] = (float) (t * sr);
            tank[i].prepare ((int) ((t + 0.002) * sr) + 4);
            keep[i] = (float) std::pow (10.0, -3.0 * t / seconds);
            keepHigh[i] = (float) std::pow (10.0, -3.0 * t / brightSeconds) / keep[i];
        }
        corner = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 4500.0 / sr));
        reset();
    }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            cut[ch][0].reset(); cut[ch][1].reset(); shelf[ch].reset(); early[ch].clear();
            for (auto& s : smear[ch]) s.clear();
        }
        for (int i = 0; i < lines; ++i) { tank[i].clear(); lowState[i] = 0; }
        amount.snap();
        idle = true;
    }

    void setAmount (float a) { amount.target = a; }

    void process (float* const* chans, int numSamples)
    {
        if (amount.isZero())
        {
            if (! idle) reset();
            return;
        }
        idle = false;

        for (int n = 0; n < numSamples; ++n)
        {
            if (--count <= 0)
                drift();

            float in[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                early[ch].push (cut[ch][1].process (cut[ch][0].process (chans[ch][n])));
                float x = early[ch].at ((int) (0.014 * sr));
                for (int i = 0; i < 4; ++i)
                {
                    const float g = i < 2 ? 0.72f : 0.6f, old = smear[ch][i].at (smearLength[ch][i]);
                    const float v = x - g * old;
                    smear[ch][i].push (v);
                    x = old + g * v;
                }
                in[ch] = x;
            }

            float v[lines], out[2] {};
            for (int i = 0; i < lines; ++i)
            {
                where[i] += move[i];
                const float x = tank[i].read (where[i]);
                lowState[i] += corner * (x - lowState[i]);
                v[i] = keep[i] * (lowState[i] + keepHigh[i] * (x - lowState[i]));
                out[i & 1] += (i & 2) ? -x : x;
            }

            // Every line feeds every other one, with no energy gained or lost.
            for (int half = 1; half < lines; half *= 2)
                for (int i = 0; i < lines; i += 2 * half)
                    for (int k = i; k < i + half; ++k)
                    {
                        const float a = v[k], b = v[k + half];
                        v[k] = a + b;
                        v[k + half] = a - b;
                    }
            for (int i = 0; i < lines; ++i)
                tank[i].push (0.35355339f * v[i] + ((i & 4) ? -in[i & 1] : in[i & 1]));

            const float a = amount.next();
            const float direct = 1.0f - 0.35f * a * a, wet = level * a * (0.5f + 0.5f * a);
            for (int ch = 0; ch < 2; ++ch)
                chans[ch][n] = direct * chans[ch][n] + wet * shelf[ch].process (out[ch]);
        }
    }

private:
    static constexpr int lines = 8;
    static constexpr double lineMs[lines] = { 31.7, 34.9, 41.3, 44.7, 50.9, 55.3, 61.7, 67.9 };
    static constexpr double smearMs[4] = { 4.77, 3.59, 12.73, 9.31 };
    static constexpr float level = 0.33f;

    void drift()
    {
        count = 32;
        for (int i = 0; i < lines; ++i)
        {
            phase[i] += 32.0 * (0.31 + 0.093 * i) / sr;
            phase[i] -= std::floor (phase[i]);
            const float goal = length[i] + (float) (0.00032 * sr * std::sin (juce::MathConstants<double>::twoPi * phase[i]));
            if (where[i] == 0.0f) where[i] = goal;
            move[i] = (goal - where[i]) / 32.0f;
        }
    }

    double sr = 44100.0;
    Biquad cut[2][2], shelf[2];
    DelayLine early[2], smear[2][4], tank[lines];
    int smearLength[2][4] {};
    float length[lines] {}, keep[lines] {}, keepHigh[lines] {}, lowState[lines] {}, where[lines] {}, move[lines] {};
    double phase[lines] { 0.0, 0.62, 0.27, 0.85, 0.41, 0.13, 0.74, 0.5 };
    float corner = 0.5f;
    Smooth amount;
    int count = 0;
    bool idle = true;
};
