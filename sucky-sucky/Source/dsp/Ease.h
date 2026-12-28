#pragma once
#include "Basics.h"

// Keeps the pulled-up highs from getting harsh. It only ever works on what Suck adds, so the
// highs of the track itself are never turned down.
//
// Nine narrow ranges from 3 to 12 kHz are each compared with the ones around them. One that sticks out,
// like a whistle, a ringing cymbal or the spike in an S, is pulled up less, for as long as it sticks out.
// Highs that are bright but even keep all of their pull.
class Ease
{
public:
    static constexpr int count = 9;

    void prepare (double rate)
    {
        used = 0;
        for (int i = 0; i < count; ++i)
        {
            const double hz = 3000 * std::pow (2.0, i * 0.25);
            if (hz < rate * 0.42) used = i + 1;
            const double g = std::tan (3.141592653589793 * std::min (hz, rate * 0.42) / rate);
            a1[i] = (float) (1 / (1 + g * (g + k))); a2[i] = (float) g * a1[i]; a3[i] = (float) g * a2[i];
        }
        up = 1 - (float) std::exp (-every / (rate * 0.004)); down = 1 - (float) std::exp (-every / (rate * 0.050));
        glide = 1 - (float) std::exp (-1 / (rate * 0.003));
        reset();
    }
    void reset()
    {
        for (auto& side : s1) for (auto& s : side) s = 0;
        for (auto& side : s2) for (auto& s : side) s = 0;
        for (int i = 0; i < count; ++i) sum[i] = energy[i] = cut[i] = target[i] = 0;
        wait = 0;
    }

    // x holds the highs. Afterwards it holds the highs that Suck may add. `pull` is how far they go up, in dB.
    void process (float* x, int channels, float pull)
    {
        for (int i = 0; i < used; ++i) cut[i] += (target[i] - cut[i]) * glide;
        for (int c = 0; c < channels; ++c)
        {
            const float in = x[c]; float away = 0;
            for (int i = 0; i < used; ++i)
            {
                const float v3 = in - s2[c][i], v1 = a1[i] * s1[c][i] + a2[i] * v3, v2 = s2[c][i] + a2[i] * s1[c][i] + a3[i] * v3;
                s1[c][i] = 2 * v1 - s1[c][i]; s2[c][i] = 2 * v2 - s2[c][i];
                const float part = k * v1; sum[i] += part * part; away += cut[i] * part;
            }
            x[c] = in - away;
        }
        if (++wait >= every) { wait = 0; decide (pull); }
    }

private:
    void decide (float pull)
    {
        float db[count];
        for (int i = 0; i < used; ++i)
        {
            const float now = sum[i] / every; sum[i] = 0;
            energy[i] += (now - energy[i]) * (now > energy[i] ? up : down);
            // Music falls off by about 2 dB per octave here, and the split to the mids takes some off the lowest two.
            db[i] = 10 * std::log10 (energy[i] + 1.0e-12f) + 0.5f * (float) i + (i == 0 ? 3.4f : i == 1 ? 1.9f : 0.0f);
        }
        for (int i = 0; i < used; ++i)
        {
            float around = 0; int n = 0;
            for (int j = 0; j < used; ++j) if (std::abs (i - j) >= 2) { around += db[j]; ++n; }
            const float out = n > 0 ? db[i] - around / (float) n - from : 0.0f;
            const float less = std::min (std::max (0.0f, out * steep), std::min (18.0f, std::max (0.0f, pull)));
            target[i] = 1 - dbToGain (-less);
        }
        // Neighbours overlap. Together they must not take away more than there is.
        for (int i = 0; i < used; ++i)
        {
            const float crowd = target[i] + 0.55f * ((i > 0 ? target[i - 1] : 0) + (i + 1 < used ? target[i + 1] : 0));
            next[i] = crowd > 1 ? target[i] / crowd : target[i];
        }
        for (int i = 0; i < used; ++i) target[i] = next[i];
    }

    static constexpr float k = 0.3f, from = 4, steep = 2;       // k: how narrow. from: how far out is still fine, in dB
    static constexpr int every = 16;
    float a1[count] = {}, a2[count] = {}, a3[count] = {}, s1[2][count] = {}, s2[2][count] = {};
    float sum[count] = {}, energy[count] = {}, cut[count] = {}, target[count] = {}, next[count] = {};
    float up = 0, down = 0, glide = 0;
    int used = count, wait = 0;
};
