#pragma once
#include "Basics.h"

namespace dsp
{
// Presence: brings a reverb closer without making it louder or fizzy.
//   Body     evens it out: loud moments come down and the quiet tail comes up, judged against its own recent
//            level, so it does the same on a quiet track as on a loud one and the volume stays about the same
//   Clarity  a wide, gentle lift around 3 kHz, well under the harsh highs
//   Mud      a little less around 380 Hz
// On Shadow the knob also brings the first bounces forward (in Rooms.h).
class Presence
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; amount.prepare (fs / step, 0.03); quick[0] = rate (0.010, fs); quick[1] = rate (0.110, fs); slow[0] = rate (0.35, fs / step); slow[1] = rate (1.8, fs / step); reset();
    }
    void reset() { amount.snap(); for (auto& c : eq) for (auto& b : c) b.reset(); now = average = 0; volume = 1; slide = 0; count = 0; shape(); }
    void set (float a) { amount.target = a; }
    void process (float& l, float& r)
    {
        if (amount.target == 0 && amount.now == 0) return;
        const float power = 0.5f * (l * l + r * r); now += quick[power < now] * (power - now);
        if (--count <= 0)
        {
            count = step; amount.next(); if (amount.target == 0 && amount.now < 1e-4f) amount.now = 0;
            average += slow[now < average] * (now - average);
            const float dB = clamp (4.3429448f * std::log ((average + 1e-10f) / (now + 1e-10f)) * 0.62f, -9, 9);
            slide = (gain (amount.now * (dB - 1.0f)) - volume) / step; if (amount.now != shaped) shape();
        }
        volume += slide;
        l = volume * eq[0][1].process (eq[0][0].process (l)); r = volume * eq[1][1].process (eq[1][0].process (r));
    }
private:
    static constexpr int step = 32;
    void shape() { shaped = amount.now; for (auto& c : eq) { c[0].bell (fs, 3100, 0.7, 4.5 * shaped); c[1].bell (fs, 380, 0.8, -4.0 * shaped); } }
    double fs = 48000; Biquad eq[2][2]; Glide amount; float quick[2] {}, slow[2] {}, now = 0, average = 0, volume = 1, slide = 0, shaped = -1; int count = 0;
};

// Duck: turns a reverb down while something else is sounding and lets it back up in the gaps. It cares about whether
// something is playing, not how loud the track is: after something loud, room noise and breaths don't hold it down.
class Duck
{
public:
    void prepare (double sampleRate)
    {
        const double fs = sampleRate; peakUp = rate (0.0003, fs); peakDown = rate (0.012, fs); holdFor = (int) (0.012 * fs);
        dip = rate (0.004, fs / step); back = rate (0.045, fs / step); fall = (float) (6.0 * step / fs); glide = rate (0.04, fs / step); reset();
    }
    void reset() { peak = active = slide = 0; recent = -100; held = count = 0; now = target; volume = 1; }
    void set (float a) { target = a; }
    float next (float key)
    {
        const float size = std::fabs (key);
        if (size >= peak * 0.7f) held = holdFor;
        if (size > peak) peak += peakUp * (size - peak); else if (--held <= 0) peak += peakDown * (size - peak);
        if (--count <= 0)
        {
            count = step;
            const float dB = 20 * std::log10 (peak + 1e-6f); recent = std::max (dB, recent - fall);
            const float full = std::max (-34.0f, recent - 12), none = std::max (-54.0f, recent - 26), t = clamp ((dB - none) / (full - none), 0, 1), on = t * t * (3 - 2 * t);
            active += (on > active ? dip : back) * (on - active); now += glide * (target - now); if (target == 0 && now < 1e-3f) now = 0;
            const float goal = now == 0 ? 1 : gain (-deepest * now * active);
            slide = (goal - volume) / step;
        }
        return volume += slide;
    }
    float activity() const { return active; }
private:
    static constexpr int step = 16; static constexpr float deepest = 30;
    float peakUp = 0, peakDown = 0, dip = 0, back = 0, fall = 0, glide = 0, peak = 0, recent = -100, active = 0, now = 0, target = 0, volume = 1, slide = 0; int count = 0, held = 0, holdFor = 0;
};
}
