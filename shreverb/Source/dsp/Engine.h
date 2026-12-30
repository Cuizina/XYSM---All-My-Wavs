#pragma once
#include "Rooms.h"
#include "Strip.h"
#include <atomic>

namespace dsp
{
constexpr float longestWait = 0.5f;     // Delay all the way up, in seconds

// Delay: holds a reverb back. Turning it fades from the old time to the new one, so nothing changes pitch.
class Wait
{
public:
    void prepare (double sampleRate) { fs = sampleRate; for (auto& d : line) d.prepare ((int) (longestWait * fs) + 2); each = (float) (1 / (0.03 * fs)); clear(); }
    void clear() { for (auto& d : line) d.clear(); from = to = goal; fade = 1; }
    void set (float seconds) { goal = (int) (clamp (seconds, 0, longestWait) * fs + 0.5); }
    void process (float& l, float& r)
    {
        line[0].push (l); line[1].push (r);
        if (fade >= 1 && goal != to) { from = to; to = goal; fade = 0; }
        l = line[0].tap (to); r = line[1].tap (to);
        if (fade < 1) { l += (1 - fade) * (line[0].tap (from) - l); r += (1 - fade) * (line[1].tap (from) - r); fade += each; }
    }
private:
    Delay line[2]; double fs = 48000; int from = 0, to = 0, goal = 0; float fade = 1, each = 0;
};

struct Settings
{
    struct Room { bool on = false; double seconds = 1; float color = 0.5f, duck = 0, move = 0.4f, presence = 0, mix = 0.4f, delay = 0, width = 0, lowCut = lowCutOff, highCut = highCutOff; } room[3];
    float sheen = 0.5f; bool drone = false, duckDry = true, duckReverbs = false, dry = true;
};

// All three reverbs side by side, each with its own Delay, Width, Presence, Duck and Mix. The dry sound goes past them.
class Engine
{
public:
    void prepare (double fs)
    {
        shadow.prepare (fs); shade.prepare (fs); sheen.prepare (fs); calm = (int) (0.8 * fs);
        for (auto& s : strip) { s.cuts.prepare (fs); s.presence.prepare (fs); s.duck.prepare (fs); s.mix.prepare (fs, 0.03); s.width.prepare (fs, 0.03); s.wait.prepare (fs); s.quiet = 0; s.asleep = true; }
        dry.prepare (fs, 0.02); reset();
    }
    void reset() { shadow.clear(); shade.clear(); sheen.clear(); for (auto& s : strip) { s.cuts.reset(); s.presence.reset(); s.duck.reset(); s.mix.snap(); s.width.snap(); s.wait.clear(); } dry.snap(); }

    void set (const Settings& s)
    {
        now = s; const auto tint = [] (float c) { return 2.0 * c - 1.0; };
        shadow.set (s.room[0].seconds, tint (s.room[0].color), s.room[0].move, s.room[0].presence);
        shade.set (s.room[1].seconds, tint (s.room[1].color), s.room[1].move, s.room[1].presence);
        sheen.set (s.room[2].seconds, tint (s.room[2].color), s.room[2].move, s.sheen, s.drone);
        for (int i = 0; i < 3; ++i) { strip[i].presence.set (s.room[i].presence); strip[i].duck.set (s.room[i].duck); strip[i].mix.target = s.room[i].on ? 1.12f * loudness (s.room[i].mix) : 0.0f; strip[i].width.target = s.room[i].width; strip[i].wait.set (s.room[i].delay); strip[i].cuts.set (s.room[i].lowCut, s.room[i].highCut); }
        // What's left of the dry follows the highest Mix among the reverbs that are on: 80% leaves 20%, and 100% leaves none.
        float most = 0; for (auto& r : s.room) if (r.on) most = std::max (most, r.mix);
        dry.target = s.dry ? 1 - most : 0.0f;
    }
    // 100% is about as loud as the dry sound.
    static float loudness (float mix) { return std::pow (mix, 1.8f); }

    void process (float* left, float* right, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            // Something broken from another plug-in (not a number, or absurdly loud) stays out of the reverbs: they would ring with it forever.
            const float dryL = left[i], dryR = right[i]; const bool fine = std::fabs (dryL) < 1e4f && std::fabs (dryR) < 1e4f; const float l = fine ? dryL : 0, r = fine ? dryR : 0, in = std::max (std::fabs (l), std::fabs (r));
            float outL = 0, outR = 0;
            for (int k = 0; k < 3; ++k)
            {
                auto& s = strip[k];
                const float listen = k < 2 ? in : std::max (now.duckDry ? in : 0.0f, now.duckReverbs ? std::max (std::fabs (outL), std::fabs (outR)) : 0.0f);
                const float down = s.duck.next (listen);
                if (s.asleep) { if (in < 1e-6f || s.mix.target == 0) { s.mix.snap(); s.width.snap(); continue; } s.asleep = false; s.quiet = 0; }
                float a = l, b = r; s.wait.process (a, b);
                if (k == 0) shadow.process (a, b); else if (k == 1) shade.process (a, b); else sheen.process (a, b);
                // Asleep once there's nothing left to hear, so a reverb that's off or silent costs nothing.
                if ((in < 1e-6f && std::max (std::fabs (a), std::fabs (b)) < 1e-6f) || (s.mix.target == 0 && s.mix.now < 1e-5f)) { if (++s.quiet > calm) { rest (k); continue; } } else s.quiet = 0;
                s.cuts.process (a, b); s.presence.process (a, b);
                const float v = s.mix.next() * down, wide = s.width.next();
                if (wide > 1e-4f)        // the middle gives way to the sides, so it gets wider and not louder
                {
                    const float turn = 0.7853982f + 0.44f * wide, mid = 0.7071068f * std::cos (turn) * (a + b), side = 0.7071068f * std::sin (turn) * (a - b); a = mid + side; b = mid - side;
                }
                outL += v * a; outR += v * b;
            }
            const float d = dry.next(); left[i] = (dry.target == 1 && d > 0.9999f ? dryL : d * dryL) + outL; right[i] = (dry.target == 1 && d > 0.9999f ? dryR : d * dryR) + outR;
        }
        for (int k = 0; k < 3; ++k) ducked[k] = strip[k].duck.activity();
    }

    std::atomic<float> ducked[3] { 0, 0, 0 };     // how strongly each reverb is being ducked, for the picture

private:
    void rest (int k) { strip[k].asleep = true; strip[k].cuts.reset(); strip[k].presence.reset(); strip[k].wait.clear(); if (k == 0) shadow.clear(); else if (k == 1) shade.clear(); else sheen.clear(); }
    struct Strip { Cuts cuts; Presence presence; Duck duck; Wait wait; Glide mix, width; int quiet = 0; bool asleep = true; } strip[3];
    Shadow shadow; Shade shade; Sheen sheen; Glide dry; Settings now; int calm = 24000;
};
}
