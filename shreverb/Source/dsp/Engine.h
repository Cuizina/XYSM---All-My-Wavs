#pragma once
#include "Rooms.h"
#include "Strip.h"
#include <atomic>

namespace dsp
{
struct Settings
{
    struct Room { bool on = false; double seconds = 1; float color = 0.5f, duck = 0, move = 0.4f, presence = 0, mix = 0.4f; } room[3];
    float sheen = 0.5f; bool drone = false, duckDry = true, duckReverbs = false, dry = true;
};

// All three reverbs side by side, each with its own Presence, Duck and Mix. The dry sound goes past them untouched.
class Engine
{
public:
    void prepare (double fs)
    {
        shadow.prepare (fs); shade.prepare (fs); sheen.prepare (fs); calm = (int) (0.6 * fs);
        for (auto& s : strip) { s.presence.prepare (fs); s.duck.prepare (fs); s.mix.prepare (fs, 0.03); s.quiet = 0; s.asleep = true; }
        dry.prepare (fs, 0.02); reset();
    }
    void reset() { shadow.clear(); shade.clear(); sheen.clear(); for (auto& s : strip) { s.presence.reset(); s.duck.reset(); s.mix.snap(); } dry.snap(); }

    void set (const Settings& s)
    {
        now = s; const auto tint = [] (float c) { return 2.0 * c - 1.0; };
        shadow.set (s.room[0].seconds, tint (s.room[0].color), s.room[0].move, s.room[0].presence);
        shade.set (s.room[1].seconds, tint (s.room[1].color), s.room[1].move, s.room[1].presence);
        sheen.set (s.room[2].seconds, tint (s.room[2].color), s.room[2].move, s.sheen, s.drone);
        for (int i = 0; i < 3; ++i) { strip[i].presence.set (s.room[i].presence); strip[i].duck.set (s.room[i].duck); strip[i].mix.target = s.room[i].on ? loudness (s.room[i].mix) : 0.0f; }
        dry.target = s.dry ? 1.0f : 0.0f;
    }
    // 100% is about as loud as the dry sound.
    static float loudness (float mix) { return 1.12f * std::pow (mix, 1.8f); }

    // `side` is the sidechain, when it's in use: Duck listens to that instead of the dry sound.
    void process (float* left, float* right, int n, const float* sideL = nullptr, const float* sideR = nullptr)
    {
        for (int i = 0; i < n; ++i)
        {
            // Something broken from another plug-in (not a number, or absurdly loud) stays out of the reverbs: they would ring with it forever.
            const float dryL = left[i], dryR = right[i]; const bool fine = std::fabs (dryL) < 1e4f && std::fabs (dryR) < 1e4f; const float l = fine ? dryL : 0, r = fine ? dryR : 0, in = std::max (std::fabs (l), std::fabs (r)), key = sideL == nullptr ? in : std::fabs (sideL[i]) < 1e4f && std::fabs (sideR[i]) < 1e4f ? std::max (std::fabs (sideL[i]), std::fabs (sideR[i])) : 0;
            float outL = 0, outR = 0;
            for (int k = 0; k < 3; ++k)
            {
                auto& s = strip[k];
                const float listen = k < 2 ? key : std::max (now.duckDry ? key : 0.0f, now.duckReverbs ? std::max (std::fabs (outL), std::fabs (outR)) : 0.0f);
                const float down = s.duck.next (listen);
                if (s.asleep) { if (in < 1e-6f || s.mix.target == 0) { s.mix.snap(); continue; } s.asleep = false; s.quiet = 0; }
                float a = l, b = r;
                if (k == 0) shadow.process (a, b); else if (k == 1) shade.process (a, b); else sheen.process (a, b);
                // Asleep once there's nothing left to hear, so a reverb that's off or silent costs nothing.
                if ((in < 1e-6f && std::max (std::fabs (a), std::fabs (b)) < 1e-6f) || (s.mix.target == 0 && s.mix.now < 1e-5f)) { if (++s.quiet > calm) { rest (k); continue; } } else s.quiet = 0;
                s.presence.process (a, b);
                const float v = s.mix.next() * down; outL += v * a; outR += v * b;
            }
            const float d = dry.next(); left[i] = (dry.target == 1 && d > 0.9999f ? dryL : d * dryL) + outL; right[i] = (dry.target == 1 && d > 0.9999f ? dryR : d * dryR) + outR;
        }
        for (int k = 0; k < 3; ++k) ducked[k] = strip[k].duck.activity();
    }

    std::atomic<float> ducked[3] { 0, 0, 0 };     // how strongly each reverb is being ducked, for the picture

private:
    void rest (int k) { strip[k].asleep = true; strip[k].presence.reset(); if (k == 0) shadow.clear(); else if (k == 1) shade.clear(); else sheen.clear(); }
    struct Strip { Presence presence; Duck duck; Glide mix; int quiet = 0; bool asleep = true; } strip[3];
    Shadow shadow; Shade shade; Sheen sheen; Glide dry; Settings now; int calm = 24000;
};
}
