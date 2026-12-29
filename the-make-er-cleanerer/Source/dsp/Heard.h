#pragma once
#include "Shape.h"

// What the plug-in heard while it was listening: how loud the loud moments are in every third of an octave.
// From that comes a threshold for a band anywhere on the graph, so moving a band moves its threshold along.
struct Heard
{
    static constexpr int points = 29;
    static float hz (int i) { return 25.0f * std::exp2 ((float) i / 3.0f); }      // 25 Hz to 16 kHz

    // A balanced mix, in dB per third of an octave. Only its shape counts.
    static float balance (float f)
    {
        static constexpr float at[][2] = { { 25, -14 }, { 40, -4 }, { 60, 0 }, { 100, 0 }, { 200, -2.5f }, { 400, -4.5f }, { 1000, -7.5f }, { 2000, -9.5f }, { 4000, -12 }, { 8000, -16 }, { 16000, -24 } };
        for (size_t i = 1; i < std::size (at); ++i)
            if (f <= at[i][0]) { const float u = std::log (f / at[i - 1][0]) / std::log (at[i][0] / at[i - 1][0]); return at[i - 1][1] + (at[i][1] - at[i - 1][1]) * std::max (0.0f, u); }
        return -24;
    }

    Heard() { for (int c = 0; c < 3; ++c) for (int i = 0; i < points; ++i) level[c][i] = balance (hz (i)) - (c == side ? 29.0f : 19.0f); }     // before it has listened: a usual mix, not yet mastered

    float threshold (const BandSettings& b) const
    {
        const auto& mine = level[(size_t) b.channel];
        // How the whole sound sits against a balanced one, by the middle value.
        std::array<float, points> offs; int n = 0;
        for (int i = 2; i < points - 2; ++i) offs[(size_t) n++] = mine[(size_t) i] - balance (hz (i));
        std::nth_element (offs.begin(), offs.begin() + n / 2, offs.begin() + n); const float middle = offs[(size_t) (n / 2)];

        double all = 0, even = 0;
        for (int i = 0; i < points; ++i)
        {
            const float w = Ear::power (b, hz (i));
            all += w * std::pow (10.0, mine[(size_t) i] * 0.1); even += w * std::pow (10.0, (balance (hz (i)) + middle) * 0.1);
        }
        const float loud = 10.0f * (float) std::log10 (all + 1.0e-12), tooLoud = loud - 10.0f * (float) std::log10 (even + 1.0e-12);
        // Just under the loudest moments. A range that sticks out of the mix is held a little lower, one that is weak is left alone more.
        const float lower = 0.8f * std::clamp (tooLoud - 1.5f, 0.0f, 10.0f) - 0.4f * std::clamp (-tooLoud - 4, 0.0f, 10.0f);
        return std::clamp (loud - under (b.freq) - (b.mode == spectral ? spectralUnder : 0) - lower, -60.0f, 0.0f);
    }
    // How far under the loud moments a threshold sits. The lows and low mids are held most of the time, slowly and evenly,
    // which is what tightens a mix. Further up only the hits that jump out are caught, so it stays lively.
    static float under (float hz) { return 1.5f + 5.0f * smooth (std::log2 (1500.0f / hz) / 3.2f); }
    static constexpr float spectralUnder = 6;

    std::array<std::array<float, points>, 3> level;
};

// Listens to a few seconds of sound, not counting silence, and fills in Heard.
struct Listener
{
    static constexpr float seconds = 6;
    float first = 2;                // when it reads for the first time, in seconds

    void prepare (double sampleRate)
    {
        rate = sampleRate; blockSize = (int) (rate * 0.05); most = (int) (seconds / 0.05f);
        blocks.assign ((size_t) most, {}); order.resize ((size_t) most);
        for (int i = 0; i < Heard::points; ++i)
        {
            const float g = (float) std::tan (3.141592653589793 * std::min ((double) Heard::hz (i), rate * 0.45) / rate);
            a1[i] = 1 / (1 + g * (g + damp)); a2[i] = g * a1[i]; a3[i] = g * a2[i];
        }
        start();
    }
    void start() { count = 0; begin(); std::fill (&memory[0][0][0], &memory[0][0][0] + 8 * Heard::points, 0.0f); }

    // True when there is something new to read out.
    bool add (float l, float r)
    {
        const float in[2] { l, r }; float out[2][Heard::points];
        for (int c = 0; c < 2; ++c)
        {
            float x[Heard::points]; for (auto& v : x) v = in[c];
            for (int stage = 0; stage < 2; ++stage)
            {
                float *s1 = memory[c * 2 + stage][0], *s2 = memory[c * 2 + stage][1];
                for (int i = 0; i < Heard::points; ++i)
                {
                    const float v3 = x[i] - s2[i], v1 = a1[i] * s1[i] + a2[i] * v3, v2 = s2[i] + a2[i] * s1[i] + a3[i] * v3;
                    s1[i] = 2 * v1 - s1[i]; s2[i] = 2 * v2 - s2[i]; x[i] = damp * v1;
                }
            }
            for (int i = 0; i < Heard::points; ++i) out[c][i] = x[i];
        }
        for (int i = 0; i < Heard::points; ++i)
        {
            const float a = std::abs (out[0][i]), b = std::abs (out[1][i]), m = std::abs (out[0][i] + out[1][i]) * 0.5f, s = std::abs (out[0][i] - out[1][i]) * 0.5f;
            now.peak[0][i] = std::max (now.peak[0][i], std::max (a, b)); now.peak[1][i] = std::max (now.peak[1][i], m); now.peak[2][i] = std::max (now.peak[2][i], s);
        }
        now.power += (double) (l * l + r * r);
        if (++filled < blockSize) return false;
        now.power /= 2.0 * blockSize;
        const bool sound = now.power > 1.0e-5;      // -50 dB
        if (sound && count < most) blocks[(size_t) count++] = now;
        begin();
        return sound && (count == most || count == (int) (first / 0.05f));
    }
    bool done() const { return count >= most; }
    float progress() const { return (float) count / (float) most; }

    // The loud moments: the blocks within 15 dB of the loudest, and of those the level that one in five goes over.
    void read (Heard& to, float& loudness)
    {
        double top = 0, sum = 0; int kept = 0;
        for (int b = 0; b < count; ++b) top = std::max (top, blocks[(size_t) b].power);
        for (int b = 0; b < count; ++b) if (blocks[(size_t) b].power > top * 0.0316) { order[(size_t) kept++] = b; sum += blocks[(size_t) b].power; }
        if (kept == 0) return;
        loudness = 10 * (float) std::log10 (sum / kept);
        const int at = std::min (kept - 1, kept * 4 / 5);
        for (int c = 0; c < 3; ++c) for (int i = 0; i < Heard::points; ++i)
        {
            std::nth_element (order.begin(), order.begin() + at, order.begin() + kept, [&] (int a, int b) { return blocks[(size_t) a].peak[c][i] < blocks[(size_t) b].peak[c][i]; });
            to.level[(size_t) c][(size_t) i] = std::max (-90.0f, gainToDb (blocks[(size_t) order[(size_t) at]].peak[c][i]));
        }
    }

private:
    void begin() { now = {}; filled = 0; }
    static constexpr float damp = 1 / 3.0f;
    struct Block { float peak[3][Heard::points] = {}; double power = 0; };
    double rate = 48000;
    int blockSize = 2400, most = 120, count = 0, filled = 0;
    Block now;
    std::vector<Block> blocks;
    std::vector<int> order;
    float a1[Heard::points], a2[Heard::points], a3[Heard::points], memory[4][2][Heard::points] = {};
};
