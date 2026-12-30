#pragma once
#include "Basics.h"

namespace dsp
{
// The room all three reverbs are built on: sixteen delays that all feed each other without gaining or
// losing energy, each with its own losses, so the decay time is exact in the lows, the mids and the highs.
// Every delay drifts on its own, which keeps the tail from ringing on one note.
struct TankShape
{
    double shortest, longest;       // of the delays, ms
    double inner;                   // smears inside the loop, as a part of each delay. 0 is none
    float  innerGain;
    double drift, driftRate;        // how far the delays move with Move all the way up (ms), and how fast (Hz)
};

class Tank
{
public:
    static constexpr int lines = 16;

    void prepare (double sampleRate, const TankShape& s)
    {
        fs = sampleRate; shape = s; smearing = s.inner > 0;
        static constexpr float uneven[lines] = { 0, .31f, -.22f, .14f, -.37f, .27f, -.08f, .38f, -.29f, .11f, .33f, -.18f, .24f, -.33f, .07f, 0 };
        for (int i = 0; i < lines; ++i)
        {
            const double ms = s.shortest * std::pow (s.longest / s.shortest, (i + uneven[i]) / (lines - 1.0));
            const int inside = smearing ? prime ((int) (ms * s.inner * (0.8 + 0.4 * std::fabs (uneven[(i * 5) & 15]) / 0.38) * 0.001 * fs)) : 0;
            base[i] = (float) prime ((int) (ms * 0.001 * fs) - inside); innerLength[i] = inside;
            line[i].prepare ((int) base[i] + (int) (s.drift * 0.0011 * fs) + 8);
            if (smearing) inner[i].prepare (inside);
            speed[i] = (float) (s.driftRate * (0.55 + 0.9 * ((i * 7) % lines) / 15.0) * step / fs);
        }
        size.prepare (fs / step, 0.25); move.prepare (fs / step, 0.1); hold.prepare (fs / step, 0.06);
        clear();
    }

    void clear()
    {
        for (int i = 0; i < lines; ++i) { line[i].clear(); inner[i].clear(); low[i] = high[i] = 0; phase[i] = (float) ((i * 11) % lines) / lines; wander[i] = 0; aim[i] = random.next() * 2 - 1; where[i] = base[i] * size.target; slide[i] = 0; }
        size.snap(); move.snap(); hold.snap(); count = 0; setLosses();
    }

    // Seconds for the tail to drop 60 dB in the mids; the lows and highs as a part of that; where they split.
    void decay (double seconds, double lows, double highs, double lowSplit, double highSplit)
    {
        t60 = seconds; lowPart = lows; highPart = highs;
        kLow = (float) (1 - std::exp (-2 * pi * lowSplit / fs)); kHigh = (float) (1 - std::exp (-2 * pi * std::min (highSplit, fs * 0.45) / fs));
        stale = true;
    }

    void process (float inL, float inR, float& outL, float& outR)
    {
        if (--count <= 0) control();

        // Different signs for each side and each way, so mono comes out wide and left stays a little left.
        static constexpr float inLeft[lines]   = { 1, 1,-1, 1,-1,-1, 1, 1,-1, 1, 1,-1, 1,-1,-1,-1 }, inRight[lines]  = { 1,-1, 1, 1, 1,-1,-1,-1,-1, 1,-1, 1,-1,-1, 1, 1 };
        static constexpr float outLeft[lines]  = { 1,-1,-1, 1, 1, 1,-1, 1, 1,-1, 1,-1,-1, 1,-1,-1 }, outRight[lines] = { 1, 1, 1,-1, 1,-1, 1, 1,-1,-1,-1, 1,-1, 1, 1,-1 };

        float v[lines], l = 0, r = 0;
        for (int i = 0; i < lines; ++i) { where[i] += slide[i]; v[i] = line[i].read (where[i]); }
        if (alive > 0)          // holding: the loop stands still and only what's heard moves
            for (int i = 0; i < lines; ++i) { ear[i] += earSlide[i]; const float x = v[i] + alive * (line[i].read (ear[i]) - v[i]); l += outLeft[i] * x; r += outRight[i] * x; }
        else
            for (int i = 0; i < lines; ++i) { l += outLeft[i] * v[i]; r += outRight[i] * v[i]; }
        outL = 0.25f * l; outR = 0.25f * r;

        for (int i = 0; i < lines; ++i)
        {
            low[i] += kLow * (v[i] - low[i]); high[i] += kHigh * (v[i] - high[i]);
            v[i] = keepMid[i] * v[i] + keepLow[i] * low[i] + keepHigh[i] * (v[i] - high[i]);
        }
        if (smearing)
            for (int i = 0; i < lines; ++i) v[i] = inner[i].process (v[i], (i & 1) ? -shape.innerGain : shape.innerGain);

        for (int half = 1; half < lines; half *= 2)
            for (int i = 0; i < lines; i += 2 * half)
                for (int k = i; k < i + half; ++k) { const float a = v[k], b = v[k + half]; v[k] = a + b; v[k + half] = a - b; }
        for (int i = 0; i < lines; ++i) line[i].push (0.25f * (v[i] + inLeft[i] * inL + inRight[i] * inR));
    }

    Glide size, move, hold;         // size of the room (1 = as designed), Move, and 1 while a note is held

private:
    static constexpr int step = 32;

    void control()
    {
        count = step; size.next(); move.next(); hold.next();
        if (hold.target == 0 && hold.now < 1e-4f) hold.now = 0;
        if (hold.target == 1 && hold.now > 0.9999f) hold.now = 1;
        alive = hold.now;
        const float reach = (float) (shape.drift * 0.001 * fs), depth = reach * move.now;
        const auto k = (float) (1 - std::exp (-step * 2 * pi * shape.driftRate * 0.7 / fs));
        for (int i = 0; i < lines; ++i)
        {
            phase[i] += speed[i]; if (phase[i] >= 1) { phase[i] -= 1; aim[i] = random.next() * 2 - 1; }
            wander[i] += k * (aim[i] - wander[i]);
            const float swing = 0.7f * std::sin (6.2831853f * phase[i]) + 0.6f * wander[i];
            const float still = std::max (4.0f, base[i] * size.now), moving = std::max (3.0f, still + depth * swing * 0.5f);
            // While holding, every delay sits on a whole sample. Nothing is lost there, so the note never fades.
            const float goal = hold.now == 1 ? std::round (still) : moving + hold.now * (std::round (still) - moving);
            slide[i] = (goal - where[i]) / step;
            if (hold.now == 1 && std::fabs (goal - where[i]) < 1e-3f) { where[i] = goal; slide[i] = 0; }
            const float heard = std::max (3.0f, still - reach * 0.6f + 0.5f * reach * (0.35f + 0.65f * move.now) * swing);
            if (alive <= 0 || ear[i] < 3) ear[i] = heard;
            earSlide[i] = (heard - ear[i]) / step;
        }
        if (stale || size.now != sizeSet || hold.now != holdSet) setLosses();
    }

    void setLosses()
    {
        stale = false; sizeSet = size.now; holdSet = hold.now;
        for (int i = 0; i < lines; ++i)
        {
            const double t = (base[i] * size.now + innerLength[i]) / fs, drop = -3 * t / t60 * (1 - hold.now);
            const auto mid = (float) std::pow (10.0, drop);
            keepMid[i] = mid; keepLow[i] = (float) std::pow (10.0, drop / lowPart) - mid; keepHigh[i] = (float) std::pow (10.0, drop / highPart) - mid;
        }
    }

    static int prime (int n) { for (n = std::max (3, n | 1);; n += 2) { bool ok = true; for (int d = 3; d * d <= n && ok; d += 2) ok = n % d != 0; if (ok) return n; } }

    double fs = 48000; TankShape shape {}; bool smearing = false, stale = true;
    double t60 = 1, lowPart = 1, highPart = 1;
    Delay line[lines]; Smear inner[lines]; Random random;
    float base[lines] {}, where[lines] {}, slide[lines] {}, ear[lines] {}, earSlide[lines] {}, low[lines] {}, high[lines] {}, phase[lines] {}, speed[lines] {}, wander[lines] {}, aim[lines] {};
    float keepLow[lines] {}, keepMid[lines] {}, keepHigh[lines] {}, kLow = 0, kHigh = 1, alive = 0, sizeSet = -1, holdSet = -1;
    int innerLength[lines] {}, count = 0;
};
}
