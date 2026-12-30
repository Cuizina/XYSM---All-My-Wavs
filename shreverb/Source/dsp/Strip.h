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

// Low Cut and High Cut: soft ones, on one reverb. At their far ends they're out of the way completely.
constexpr float lowCutOff = 20, lowCutMost = 1000, highCutMost = 1000, highCutOff = 20000;     // Hz
class Cuts
{
public:
    void prepare (double sampleRate) { fs = sampleRate; for (auto* c : { &low, &high }) { c->amount.prepare (fs, 0.02); c->at.prepare (fs / step, 0.03); } reset(); }
    void reset() { for (auto* c : { &low, &high }) { c->amount.snap(); c->at.snap(); c->clear(); } count = 0; }
    void set (float lowHz, float highHz) { low.aim (lowHz, lowHz > lowCutOff * 1.002f); high.aim (highHz, highHz < highCutOff * 0.998f); }
    void process (float& l, float& r)
    {
        const bool turn = --count <= 0; if (turn) count = step;
        low.run (l, r, turn, fs, false); high.run (l, r, turn, fs, true);
    }
private:
    static constexpr int step = 16;
    struct Cut      // two one-pole filters in a row: 6 dB down where the knob points, and a slope that builds up slowly to 12 dB an octave
    {
        void clear() { for (auto& s : store) s = 0; }
        void aim (float hz, bool on) { if (on) { at.target = std::log (hz); if (amount.now < 1e-4f && amount.target == 0) at.snap(); } amount.target = on ? 1.0f : 0.0f; }
        void run (float& l, float& r, bool turn, double fs, bool keepLow)
        {
            if (amount.target == 0 && amount.now < 1e-5f) { if (amount.now != 0) { amount.now = 0; clear(); } return; }
            if (turn) { const double t = std::tan (pi * std::min ((double) std::exp (at.next()), fs * 0.45) / fs); g = (float) (t / (1 + t)); }
            const float a = amount.next(); int k = 0;
            for (float* x : { &l, &r }) { float y = *x; for (int i = 0; i < 2; ++i, ++k) { const float v = g * (y - store[k]), lp = v + store[k]; store[k] = lp + v; y = keepLow ? lp : y - lp; } *x += a * (y - *x); }
        }
        Glide amount, at; float g = 0, store[4] {};
    } low, high;
    double fs = 48000; int count = 0;
};

// Duck: turns a reverb down for the start of every note, word and hit, and brings it right back.
//   While something new comes in, the reverb steps aside, up to 24 dB.
//   While that same sound just goes on, the reverb is already coming back and stays a little under it, 7 dB at most.
//   When it stops, the reverb is all there within a few hundredths of a second.
// It cares about how the sound moves, not how loud the track is, and room noise and breaths don't hold it down.
class Duck
{
public:
    void prepare (double sampleRate)
    {
        const double fs = sampleRate; peakUp = rate (0.0003, fs); peakDown = rate (0.008, fs); holdFor = (int) (0.010 * fs);
        dip = rate (0.003, fs / step); back = rate (0.032, fs / step); fall = (float) (6.0 * step / fs); glide = rate (0.04, fs / step);
        learn = rate (0.045, fs / step); forget = rate (0.030, fs / step); reset();
    }
    void reset() { peak = active = slide = 0; recent = usual = -100; held = count = 0; now = target; volume = 1; }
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
            const float here = smooth ((dB - std::max (-54.0f, recent - 26)) / 14), fresh = smooth ((dB - usual - 2) / 9);
            usual += (dB > usual ? learn : forget) * (dB - usual);
            const float goal = here * (staying + (1 - staying) * fresh);
            active += (goal > active ? dip : back) * (goal - active); now += glide * (target - now); if (target == 0 && now < 1e-3f) now = 0;
            slide = ((now == 0 ? 1 : gain (-deepest * now * active)) - volume) / step;
        }
        return volume += slide;
    }
    float activity() const { return active; }
private:
    static float smooth (float t) { t = clamp (t, 0, 1); return t * t * (3 - 2 * t); }
    static constexpr int step = 16; static constexpr float deepest = 24, staying = 0.29f;
    float peakUp = 0, peakDown = 0, dip = 0, back = 0, fall = 0, glide = 0, learn = 0, forget = 0, peak = 0, recent = -100, usual = -100, active = 0, now = 0, target = 0, volume = 1, slide = 0; int count = 0, held = 0, holdFor = 0;
};
}
