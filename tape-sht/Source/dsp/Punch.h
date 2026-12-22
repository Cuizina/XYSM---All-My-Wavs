#pragma once

#include <juce_core/juce_core.h>
#include <cmath>

// Aggression: a transient shaper, nothing else. It lifts the front edge of each hit. It compares a
// fast and a slow reading of the level; while the fast one is ahead, a hit is
// starting. Because it compares rather than using a threshold, quiet and loud hits
// get the same lift. This is only a gain change, there is no saturation or drive.
class Punch
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        auto coeff = [this] (double seconds) { return (float) (1.0 - std::exp (-1.0 / (seconds * sr))); };
        fastUp = coeff (0.001);
        slowUp = coeff (0.035);
        down   = coeff (0.090);
        gainUp = coeff (0.0008);
        gainDown = coeff (0.025);
        glide  = coeff (0.02);
        reset();
    }

    void reset() { fast = slow = 0.0f; gainDb = 0.0f; amount = target; }
    void setAmount (float a) { target = a; }

    void process (float* l, float* r, int numSamples)
    {
        for (int n = 0; n < numSamples; ++n)
        {
            const float p = juce::jmax (std::abs (l[n]), std::abs (r[n]));
            fast += (p > fast ? fastUp : down) * (p - fast);
            slow += (p > slow ? slowUp : down) * (p - slow);
            amount += glide * (target - amount);

            if (amount < 1.0e-4f)
            {
                gainDb = 0.0f;
                continue;
            }

            // A held note sits a few dB apart too, so only count what's above that.
            const float ahead = 20.0f * std::log10 ((fast + 1.0e-4f) / (slow + 1.0e-4f)) - 4.0f;
            const float want = ahead > 0.0f ? maxBoostDb * ahead / (ahead + 6.0f) : 0.0f;
            gainDb += (want > gainDb ? gainUp : gainDown) * (want - gainDb);

            const float g = std::exp (0.115129f * gainDb * amount);
            l[n] *= g;
            r[n] *= g;
        }
    }

private:
    static constexpr float maxBoostDb = 16.0f;
    double sr = 44100.0;
    float fastUp = 0, slowUp = 0, down = 0, gainUp = 0, gainDown = 0, glide = 0;
    float fast = 0, slow = 0, gainDb = 0, amount = 0, target = 0;
};
