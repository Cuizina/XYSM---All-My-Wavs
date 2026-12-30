#pragma once
#include "Tank.h"

namespace dsp
{
// Color, from warm (-1) to cold (1). It changes how fast the highs die inside the room and the tone on the way
// out, so cold is airy and lean and warm is dark and full, like a different room and not just a filter.
struct Tone
{
    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { for (auto& c : f) for (auto& b : c) b.reset(); }
    void set (double x, double soft)
    {
        const double up = std::max (0.0, x), down = std::max (0.0, -x);
        for (auto& c : f)
        {
            c[0].shelf (fs, 4200, 4.0 * up - 9.0 * down, true);
            c[1].shelf (fs, 300, -6.0 * up + 1.5 * down, false);
            c[2].lowPass (fs, soft * std::pow (2.0, up * 0.6 - down * 0.8), 0.6);
        }
    }
    void process (float& l, float& r) { l = f[0][2].process (f[0][1].process (f[0][0].process (l))); r = f[1][2].process (f[1][1].process (f[1][0].process (r))); }
    static double highs (double x) { return std::pow (2.0, x * 0.75); }
    double fs = 48000; Biquad f[2][3];
};

struct Smears
{
    void prepare (double fs, std::initializer_list<double> ms, float gain)
    {
        g = gain; count = 0;
        for (double t : ms) { s[0][count].prepare ((int) (t * 0.001 * fs) | 1); s[1][count].prepare ((int) (t * 1.083 * 0.001 * fs) | 1); ++count; }
    }
    void clear() { for (auto& c : s) for (int i = 0; i < count; ++i) c[i].clear(); }
    void process (float& l, float& r) { for (int i = 0; i < count; ++i) { l = s[0][i].process (l, g); r = s[1][i].process (r, g); } }
    Smear s[2][6]; int count = 0; float g = 0.7f;
};

// Shadow: a plate. What makes a real plate sit so well on vocals and drums is that it starts at once with no
// separate echoes, is dense from the first moment, lets the highs arrive a hair before the lows (a sheet of steel
// carries them faster), and loses its highs quickly, so an S never rings. The lows are kept out of it.
class Shadow
{
public:
    static constexpr double shortest = 0.1, longest = 1.8;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        tank.prepare (fs, { 4.1, 37.0, 0.0, 0.0, 0.6, 0.9 });
        smears.prepare (fs, { 1.31, 2.17, 3.67, 5.23 }, 0.62f); tone.prepare (fs);
        for (int c = 0; c < 2; ++c) { cut[c][0].highPass (fs, 170, 0.54); cut[c][1].highPass (fs, 170, 1.31); first[c].prepare ((int) (0.045 * fs)); }
        const double late = 0.0052 * fs / stages; bend = (float) ((1 - late) / (1 + late));
        for (int c = 0; c < 2; ++c) for (int i = 0; i < taps; ++i) tapAt[c][i] = (int) (tapMs[c][i] * 0.001 * fs);
        close.prepare (fs); level.prepare (fs, 0.05); clear();
    }
    void clear() { tank.clear(); smears.clear(); tone.reset(); for (int c = 0; c < 2; ++c) { cut[c][0].reset(); cut[c][1].reset(); first[c].clear(); std::fill (steel[c], steel[c] + stages, Pair {}); } close.snap(); level.snap(); }

    void set (double seconds, double color, float move, float presence)
    {
        const double room = std::pow (std::min (1.0, seconds / 1.2), 0.32);
        tank.size.target = (float) room; tank.move.target = move;
        tank.decay (seconds, 0.9, std::min (1.0, 0.52 * Tone::highs (color)), 250, 5200 * std::pow (2.0, color * 0.5));
        tone.set (color, 14000);
        close.target = 1.0f + 1.0f * presence;                // the first bounces come forward
        level.target = (float) (1.12 * std::pow (0.35 / seconds, 0.38) / (1 + 0.62 * presence));
    }

    void process (float& l, float& r)
    {
        float x[2] { cut[0][1].process (cut[0][0].process (l)), cut[1][1].process (cut[1][0].process (r)) };
        for (int c = 0; c < 2; ++c) for (auto& s : steel[c]) { const float y = bend * x[c] + s.x - bend * s.y; s.x = x[c]; s.y = y; x[c] = y; }
        smears.process (x[0], x[1]);
        first[0].push (x[0]); first[1].push (x[1]);
        float near[2] {};
        for (int c = 0; c < 2; ++c) for (int i = 0; i < taps; ++i) near[c] += tapGain[i] * first[(c + i) & 1].tap (tapAt[c][i]);
        float a, b; tank.process (x[0], x[1], a, b);
        const float n = close.next(), v = level.next();
        l = v * (a + n * near[0]); r = v * (b + n * near[1]); tone.process (l, r);
    }

private:
    static constexpr int stages = 28, taps = 6;
    static constexpr double tapMs[2][taps] = { { 0.4, 4.3, 9.1, 13.7, 21.1, 29.3 }, { 0.9, 5.2, 7.9, 15.1, 19.3, 31.1 } };
    static constexpr float tapGain[taps] = { 0.5f, 0.42f, -0.36f, 0.3f, -0.24f, 0.17f };
    struct Pair { float x = 0, y = 0; };
    double fs = 48000; Tank tank; Smears smears; Tone tone; Biquad cut[2][2]; Delay first[2]; Pair steel[2][stages]; float bend = 0; int tapAt[2][taps] {}; Glide close, level;
};

// Shade: a hall in the spirit of the big digital reverbs of the late 70s and early 80s. A moment of space before it
// starts, a soft build-up, lows that hang on longer than the mids, highs that melt away, and a tail that's always
// moving like a slow chorus. That movement is why those boxes sound lush and never metallic.
class Shade
{
public:
    static constexpr double shortest = 0.6, longest = 15.0;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        tank.prepare (fs, { 27.0, 83.0, 0.3, 0.55f, 2.2, 0.55 });
        smears.prepare (fs, { 3.9, 7.1, 11.9, 17.3 }, 0.68f); tone.prepare (fs); wait.prepare (fs / 32, 0.3);
        for (int c = 0; c < 2; ++c) { cut[c].highPass (fs, 95, 0.6); before[c].prepare ((int) (0.06 * fs)); }
        level.prepare (fs, 0.05); clear();
    }
    void clear() { tank.clear(); smears.clear(); tone.reset(); for (int c = 0; c < 2; ++c) { cut[c].reset(); before[c].clear(); } wait.snap(); at = wait.now; go = 0; count = 0; level.snap(); }

    void set (double seconds, double color, float move, float)
    {
        const double part = std::min (1.0, std::log (seconds / shortest) / std::log (6.0 / shortest));      // the room itself is full size from 6 seconds on
        tank.size.target = (float) (0.62 + 0.38 * part); tank.move.target = move; wait.target = (float) ((0.004 + 0.016 * part) * fs);
        tank.decay (seconds, 1.22 - 0.15 * color, std::min (1.0, 0.4 * Tone::highs (color)), 320, 4300 * std::pow (2.0, color * 0.5));
        tone.set (color, 11000);
        level.target = (float) (2.2 * std::pow (1.9 / seconds, 0.4));
    }

    void process (float& l, float& r)
    {
        if (--count <= 0) { count = 32; wait.next(); go = (wait.now - at) / 32; }
        at += go;
        before[0].push (cut[0].process (l)); before[1].push (cut[1].process (r));
        float x = before[0].read (at), y = before[1].read (at), a, b;
        smears.process (x, y); tank.process (x, y, a, b);
        const float v = level.next(); l = v * a; r = v * b; tone.process (l, r);
    }

private:
    double fs = 48000; Tank tank; Smears smears; Tone tone; Biquad cut[2]; Delay before[2]; Glide wait, level; float at = 8, go = 0; int count = 0;
};

// Plays what it hears an octave up, out of short overlapping pieces. Each piece starts at a slightly random place,
// so a held chord turns into a crowd of soft voices instead of one buzzing copy.
class OctaveUp
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; piece = (int) (0.115 * fs); line.prepare (2 * piece + (int) (0.05 * fs));
        for (int i = 0; i < 2; ++i) { before[i].lowPass (fs, 8200, i ? 1.31 : 0.54); after[i].lowPass (fs, 9500, 0.7); }
        thin.highPass (fs, 260, 0.6);
        shape.resize (1025); for (int i = 0; i <= 1024; ++i) shape[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2 * pi * i / 1024));
        clear();
    }
    void clear() { line.clear(); for (auto& b : before) b.reset(); after[0].reset(); thin.reset(); for (int i = 0; i < voices; ++i) { age[i] = i * piece / voices; start[i] = (float) (2 * piece); } }
    void seed (uint32_t s) { random.s = s; }

    float process (float x)
    {
        line.push (before[1].process (before[0].process (x)));
        float y = 0;
        for (int i = 0; i < voices; ++i)
        {
            if (++age[i] >= piece) { age[i] = 0; start[i] = (float) piece + 4 + random.next() * 0.045f * (float) fs; }
            const float w = (float) age[i] * 1024.0f / (float) piece; const int k = (int) w;
            y += (shape[(size_t) k] + (w - (float) k) * (shape[(size_t) std::min (k + 1, 1024)] - shape[(size_t) k])) * line.read (start[i] - (float) age[i]);
        }
        return thin.process (after[0].process (0.5f * y));
    }

private:
    static constexpr int voices = 4;
    double fs = 48000; int piece = 4000, age[voices] {}; float start[voices] {}; std::vector<float> shape; Delay line; Biquad before[2], after[2], thin; Random random;
};

// Sheen: a very long, slow room whose own tail is played back into it an octave higher, again and again. Every trip
// round adds a softer, higher layer, so the sound keeps opening upwards: that's the sparkle. The room blurs each
// layer before it's lifted again, which keeps it glowing instead of chirping.
class Sheen
{
public:
    static constexpr double shortest = 2.0, longest = 30.0;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        tank.prepare (fs, { 43.0, 137.0, 0.32, 0.6f, 3.4, 0.33 });
        smears.prepare (fs, { 7.9, 13.3, 23.9, 37.1, 51.7 }, 0.7f); tone.prepare (fs);
        for (int c = 0; c < 2; ++c) { up[c].prepare (fs); up[c].seed (c ? 991u : 57u); cut[c].highPass (fs, 130, 0.6); }
        level.prepare (fs, 0.05); glow.prepare (fs, 0.05); open.prepare (fs, 0.03); clear();
    }
    void clear() { tank.clear(); smears.clear(); tone.reset(); for (int c = 0; c < 2; ++c) { up[c].clear(); cut[c].reset(); back[c] = 0; } level.snap(); glow.snap(); open.snap(); }

    void set (double seconds, double color, float move, float sheen, bool drone)
    {
        const double part = std::min (1.0, std::log (seconds / shortest) / std::log (20.0 / shortest));     // full size from 20 seconds on
        tank.size.target = (float) (0.7 + 0.3 * part); tank.move.target = move; tank.hold.target = drone ? 1.0f : 0.0f; open.target = drone ? 0.0f : 1.0f;
        tank.decay (seconds, 1.0, std::min (1.0, 0.5 * Tone::highs (color)), 300, 5600 * std::pow (2.0, color * 0.5));
        tone.set (color, 13500);
        level.target = (float) (1.5 * std::pow (7.0 / seconds, 0.45)); glow.target = std::pow (sheen, 0.8f);
    }

    void process (float& l, float& r)
    {
        const float o = open.next(), g = glow.next() * o;
        float x = o * cut[0].process (l) + g * back[0], y = o * cut[1].process (r) + g * back[1], a, b;
        smears.process (x, y); tank.process (x, y, a, b);
        const float v = level.next(); a *= v; b *= v;
        if (glow.target > 0 || glow.now > 1e-5f) { back[0] = soft (loop * up[0].process (a)); back[1] = soft (loop * up[1].process (b)); }
        l = a; r = b; tone.process (l, r);
    }

private:
    static constexpr float loop = 1.0f;
    static float soft (float x) { return x / std::sqrt (1 + x * x * 0.5f); }      // never runs away
    double fs = 48000; Tank tank; Smears smears; Tone tone; OctaveUp up[2]; Biquad cut[2]; float back[2] {}; Glide level, glow, open;
};
}
