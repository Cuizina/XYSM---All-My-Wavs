// Offline checks for Sucky Sucky: runs audio through the plug-in, measures it, times it, and renders
// pictures of the window. Build with -DSUCKY_TESTS=ON. Give it a folder name for pictures too.
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
using Buffer = juce::AudioBuffer<float>;
constexpr double twoPi = juce::MathConstants<double>::twoPi;
constexpr int sec = 48000;
int failures = 0;
bool halve = true;          // off to look at the pull itself

void check (bool ok, const juce::String& what) { std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl; if (! ok) ++failures; }
void note (const juce::String& what) { std::cout << "        " << what << std::endl; }
juce::String f (double v, int d = 1) { return juce::String (v, d); }
void set (SuckyProcessor& p, float v) { p.apvts.getParameter (ParamIDs::suck)->setValueNotifyingHost (v); }

Buffer run (float suck, const Buffer& in, double fs = sec, int block = 512, std::function<void (SuckyProcessor&, int)> during = {})
{
    SuckyProcessor p; set (p, suck); p.engine.halve = halve;
    p.setPlayConfigDetails (2, 2, fs, block); p.prepareToPlay (fs, block);
    const int late = p.getLatencySamples(), n = in.getNumSamples();
    Buffer b (2, n + late); b.clear(); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, 0, n);
    juce::MidiBuffer midi;
    for (int at = 0; at < b.getNumSamples(); at += block)
    {
        if (during) during (p, at);
        Buffer view (b.getArrayOfWritePointers(), 2, at, juce::jmin (block, b.getNumSamples() - at)); p.processBlock (view, midi);
    }
    Buffer out (2, n); for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, b, c, late, n);
    return out;
}

Buffer make (int n, std::function<double (int)> g) { Buffer b (2, n); for (int i = 0; i < n; ++i) { const auto v = (float) g (i); b.setSample (0, i, v); b.setSample (1, i, v); } return b; }
Buffer sine (double hz, float db, int n = 2 * sec, double fs = sec) { return make (n, [=] (int i) { return dbToGain (db) * std::sin (twoPi * hz * i / fs); }); }
double rms (const Buffer& b, int from, int n) { return gainToDb (b.getRMSLevel (0, from, n)); }
double change (const Buffer& a, const Buffer& b, int from, int n) { return rms (b, from, n) - rms (a, from, n); }
double top (const Buffer& b) { return gainToDb (b.getMagnitude (0, b.getNumSamples())); }

std::vector<double> spectrum (const Buffer& b, int from)
{
    const int n = 1 << 15; juce::dsp::FFT fft (15); std::vector<float> d ((size_t) n * 2, 0.0f);
    for (int i = 0; i < n; ++i) { const double u = twoPi * i / n; d[(size_t) i] = b.getSample (0, from + i) * (float) (0.35875 - 0.48829 * std::cos (u) + 0.14128 * std::cos (2 * u) - 0.01168 * std::cos (3 * u)); }
    fft.performFrequencyOnlyForwardTransform (d.data());
    std::vector<double> e ((size_t) n / 2); for (size_t i = 0; i < e.size(); ++i) e[i] = (double) d[i] * d[i]; return e;
}
double range (const Buffer& b, int from, double lo, double hi) { double s = 1e-20; for (int k = 0; k < 24; ++k) { const auto e = spectrum (b, from + k * 6000); for (size_t i = 0; i < e.size(); ++i) { const double hz = (double) i * sec / 32768.0; if (hz >= lo && hz < hi) s += e[i]; } } return 10 * std::log10 (s); }
double dirt (const Buffer& b, double hz) { const auto e = spectrum (b, sec / 2); double tone = 0, rest = 0; for (size_t i = 4; i < e.size(); ++i) (std::abs ((double) i * sec / 32768.0 - hz) < 9 ? tone : rest) += e[i]; return 10 * std::log10 (rest / tone + 1e-30); }

Buffer drums (int n)        // kick, snare with a room behind it, hats. Peaks at -1 dB.
{
    juce::Random r (4); float hp = 0, last = 0;
    auto b = make (n, [&] (int i)
    {
        const double t = i / (double) sec, step = std::fmod (t, 0.5); const int q = (int) (std::fmod (t, 2.0) / 0.5);
        const float noise = r.nextFloat() * 2 - 1; hp = 0.7f * (hp + noise - last); last = noise;
        double d = 0.22 * hp * std::exp (-std::fmod (t, 0.125) * 55);
        if (q % 2 == 0) d += 0.9 * std::sin (twoPi * (48 * step + 3 * (1 - std::exp (-step * 30)))) * std::exp (-step * 9) + 0.5 * noise * std::exp (-step * 900);
        else d += (0.65 * noise + 0.5 * std::sin (twoPi * 190 * step)) * std::exp (-step * 20) + 0.03 * noise * std::exp (-step * 5);
        return d;
    });
    b.applyGain (dbToGain (-1) / b.getMagnitude (0, n)); return b;
}
Buffer synth (int n) { return make (n, [] (int i) { const double t = i / (double) sec, step = std::fmod (t, 0.5); double m = 0; for (int k = 0; k < 3; ++k) for (int h = 1; h < 40; ++h) m += std::sin (twoPi * (220 + 55 * k) * (1 + 0.002 * k) * h * t) / h; return 0.13 * m * std::exp (-step * 7) * std::min (1.0, step * 400); }); }
Buffer voice (int n)        // buzzing vowels with breaths between them
{
    juce::Random r (9); double p = 0, a = 0, b = 0;
    return make (n, [=] (int i) mutable
    {
        const double t = i / (double) sec, step = std::fmod (t, 1.0); p += (150 + 12 * std::sin (twoPi * 5 * t)) / sec; p -= std::floor (p);
        const double x = step < 0.6 ? (1 - 2 * p) * std::sin (juce::MathConstants<double>::pi * step / 0.6) : 0.035 * (r.nextDouble() * 2 - 1) * (step > 0.75);
        const double w = twoPi * 900 / sec; a += w * b; b += w * (x - a - 0.35 * b); return 0.55 * a + 0.1 * x + 0.002 * (r.nextDouble() - 0.5);
    });
}
double spread (const Buffer& b)     // how far apart loud and quiet moments are, in dB
{
    std::vector<double> l; for (int at = sec; at + 960 < b.getNumSamples(); at += 960) l.push_back (rms (b, at, 960)); std::sort (l.begin(), l.end());
    return l[l.size() * 9 / 10] - l[l.size() / 10];
}

void sound()
{
    const std::pair<juce::String, Buffer> tracks[] = { { "drums", drums (8 * sec) }, { "synth", synth (8 * sec) }, { "vocal", voice (8 * sec) } };
    std::cout << "Clean path\n";
    for (double hz : { 30.0, 88.3, 300.0, 2500.0, 10000.0 }) { const auto in = sine (hz, -30); check (std::abs (change (in, run (0, in), sec, sec / 2)) < 0.02, "at 0% " + f (hz, 0) + " Hz goes through at the same level"); }

    halve = false;
    std::cout << "Upward only\n";
    for (double hz : { 45.0, 700.0, 8000.0 })
    {
        juce::String all; double before = 100; bool right = true;
        for (float db : { -50.0f, -40.0f, -30.0f, -20.0f, -10.0f, -3.0f }) { const auto in = sine (hz, db); const double up = change (in, run (1, in), sec, sec / 2); all << " " << f (up); right = right && up > -0.5 && up <= before + 1.5; before = up; }
        check (right && before < 1.5, "100% on " + f (hz, 0) + " Hz at -50 -40 -30 -20 -10 -3 dB:" + all);
    }
    { const auto low = sine (45, -20), mid = sine (700, -20); const double l = change (low, run (1, low), sec, sec / 2), m = change (mid, run (1, mid), sec, sec / 2); check (l < m * 0.6, "lows get less: 45 Hz +" + f (l) + ", 700 Hz +" + f (m)); }
    { const auto in = sine (1000, -95); check (std::abs (change (in, run (1, in), sec, sec / 2)) < 0.2, "near silence is left alone"); }
    for (double hz : { 40.0, 60.0, 200.0, 1000.0, 6000.0 }) { const double d = std::max (dirt (run (1, sine (hz, -8)), hz), dirt (run (1, sine (hz, -25)), hz)); check (d < -70, "a held " + f (hz, 0) + " Hz note stays clean: " + f (d) + " dB"); }
    {
        const auto left = make (3 * sec, [] (int i) { return 0.1 * std::sin (twoPi * 500 * i / sec) * (1 + std::sin (twoPi * 3 * i / sec)); }); auto in = left; in.applyGain (1, 0, in.getNumSamples(), 0.25f);
        const auto o = run (1, in); double off = 0; for (int i = 0; i < o.getNumSamples(); ++i) off = std::max (off, (double) std::abs (o.getSample (1, i) - 0.25f * o.getSample (0, i))); check (off < 1e-5, "left and right move together");
    }

    std::cout << "The suck\n";
    {   // A quiet pad, and a hit on it.
        auto in = make (4 * sec, [] (int i) { const double t = i / (double) sec; return 0.01 * std::sin (twoPi * 1000 * t) + (t > 2 && t < 2.05 ? 0.7 * std::sin (twoPi * 400 * (t - 2)) : 0); });
        for (float amount : { 0.5f, 1.0f })
        {
            const auto o = run (amount, in); juce::String way; for (int ms : { -100, 60, 100, 150, 200, 300, 500, 800 }) way << " " << f (change (in, o, 2 * sec + ms * 48, 480));
            const double before = change (in, o, sec, sec / 2), just = change (in, o, 2 * sec + 60 * 48, 480), later = change (in, o, 2 * sec + 800 * 48, 480);
            check (before - just > 9 * amount && std::abs (later - before) < 0.5, f (amount * 100, 0) + "%: pull on a pad before a hit, and 60 100 150 200 300 500 800 ms after it starts:" + way);
            check (std::abs (gainToDb (o.getMagnitude (0, 2 * sec, 480) / in.getMagnitude (0, 2 * sec, 480))) < 1.5, "the hit itself lands at " + f (gainToDb (o.getMagnitude (0, 2 * sec, 480) / in.getMagnitude (0, 2 * sec, 480)), 2) + " dB of its own level");
        }
    }
    for (auto& [name, in] : tracks) for (float amount : { 0.25f, 0.5f, 1.0f })
    {
        const auto o = run (amount, in); juce::String tone; for (auto r : { std::pair (20.0, 88.0), std::pair (88.0, 2500.0), std::pair (2500.0, 20000.0) }) tone << " " << f (range (o, 2 * sec, r.first, r.second) - range (in, 2 * sec, r.first, r.second));
        check (spread (o) < spread (in) && top (o) < top (in) + 4, name + " " + f (amount * 100, 0) + "%: loud to quiet " + f (spread (in)) + " > " + f (spread (o)) + " dB, average " + f (change (in, o, sec, 6 * sec)) + ", peak " + f (top (in)) + " > " + f (top (o)) + ", low mid high" + tone);
    }

    std::cout << "Highs\n";
    {
        auto engine = [] (Buffer b, bool ease) { Suck s; s.amount.target = 1; s.easeHighs = ease; s.halve = false; s.prepare (sec, 2); s.process (b.getArrayOfWritePointers(), b.getNumSamples()); Buffer o (2, b.getNumSamples() - s.latency()); for (int c = 0; c < 2; ++c) o.copyFrom (c, 0, b, c, s.latency(), o.getNumSamples()); return o; };
        auto up = [] (const Buffer& in, const Buffer& o, double lo, double hi) { return range (o, sec, lo, hi) - range (in, sec, lo, hi); };
        // Even highs (hiss that falls off like music) over a quiet chord, alone and with a whistle in them.
        juce::Random r (3); double low = 0;
        const auto even = make (6 * sec, [&] (int i) { low += 0.35 * ((r.nextFloat() * 2 - 1) - low); return 0.03 * low + 0.05 * std::sin (twoPi * 440 * i / sec); });
        for (double hz : { 3200.0, 4500.0, 7000.0, 10000.0 })
        {
            auto in = even; const auto whistle = sine (hz, -36, 6 * sec); for (int c = 0; c < 2; ++c) in.addFrom (c, 0, whistle, c, 0, in.getNumSamples());
            const auto with = engine (in, true), without = engine (in, false);
            const double a = up (in, without, hz * 0.99, hz * 1.01), b = up (in, with, hz * 0.99, hz * 1.01), far = hz < 6000 ? 8000 : 3500, c = up (in, without, far, far * 1.4), d = up (in, with, far, far * 1.4);
            check (b < a - 5 && b > -0.5 && std::abs (c - d) < 2.5, "a whistle at " + f (hz, 0) + " Hz goes up " + f (b) + " dB, not " + f (a) + "; the highs around it " + f (d) + ", were " + f (c));
        }
        { const auto with = engine (even, true), without = engine (even, false); const double a = up (even, without, 3000, 12000), b = up (even, with, 3000, 12000); check (a - b < 1.0, "even highs keep their pull: " + f (b) + " of " + f (a) + " dB"); }
        { const auto hats = drums (6 * sec); const double a = up (hats, engine (hats, false), 3000, 12000), b = up (hats, engine (hats, true), 3000, 12000), s0 = spread (engine (hats, false)), s1 = spread (engine (hats, true)); check (std::abs (a - b) < 1.5 && std::abs (s0 - s1) < 3, "drums keep their bite: highs " + f (b) + " of " + f (a) + " dB, loud to quiet " + f (s1) + " and " + f (s0)); }
        {   // An S: a hump of noise around 6.5 kHz, with a voice before it.
            juce::Random q (5); double a = 0, b = 0; const auto s = make (6 * sec, [&] (int i) { const double t = std::fmod (i / (double) sec, 0.5), w = twoPi * 6500 / sec, x = t > 0.3 && t < 0.42 ? q.nextDouble() * 2 - 1 : 0; a += w * b; b += w * (0.08 * x - a - 0.5 * b); return 0.5 * b + (t < 0.28 ? 0.06 * std::sin (twoPi * 300 * i / sec) : 0) + 0.0005 * (q.nextDouble() - 0.5); });
            const double p = up (s, engine (s, false), 4000, 10000), m = up (s, engine (s, true), 4000, 10000); check (m < p - 2 && m > 0, "an S goes up " + f (m) + " dB, not " + f (p));
        }
    }

    std::cout << "Half the loudness\n";
    for (auto& [name, loud] : tracks) for (float down : { 0.0f, -14.0f }) for (float amount : { 0.5f, 1.0f })
    {
        auto in = loud; in.applyGain (dbToGain (down));
        halve = false; const double all = change (in, run (amount, in), 2 * sec, 6 * sec); halve = true; const double left = change (in, run (amount, in), 2 * sec, 6 * sec);
        check (std::abs (left - all * 0.5) < 0.8, name + " at " + f (top (in)) + " dB, " + f (amount * 100, 0) + "%: " + f (all) + " dB louder becomes " + f (left));
    }
    {   // Eight quiet seconds, then the drop, then quiet again.
        auto in = make (24 * sec, [] (int i) { return 0.02 * std::sin (twoPi * 500 * i / sec); }); for (int c = 0; c < 2; ++c) in.addFrom (c, 8 * sec, tracks[0].second, c, 0, 8 * sec);
        const auto o = run (1, in); halve = false; const auto whole = run (1, in); halve = true; juce::String way; auto back = [&] (double t) { return change (whole, o, (int) (t * sec), 480); };
        for (double t : { 7.0, 8.0, 8.01, 8.02, 8.03, 8.05, 8.1, 8.2, 8.5, 9.0, 12.0, 20.0, 23.9 }) way << " " << f (back (t));
        check (back (8.03) > -3.2 && back (9) > -2.5, "turned down before a drop, and 0 0.01 0.02 0.03 0.05 0.1 0.2 0.5 1 4 s into it, then 4 and 8 s after it:" + way);
        const auto turned = run (0.2f, tracks[1].second, sec, 480, [] (SuckyProcessor& p, int at) { if (at == 4 * sec) set (p, 1); }), there = run (1, tracks[1].second);
        check (std::abs (change (there, turned, 4 * sec + sec / 4, sec / 4)) < 0.3, "turning the dial changes the volume right away");
    }

    std::cout << "Gain Match\n";
    {
        auto on = [] (SuckyProcessor& p, bool to) { p.apvts.getParameter (ParamIDs::match)->setValueNotifyingHost (to ? 1.0f : 0.0f); };
        auto with = [&] (float amount, const Buffer& b) { return run (amount, b, sec, 480, [&] (SuckyProcessor& p, int at) { if (at == 0) { on (p, true); p.reset(); } }); };
        { SuckyProcessor p; check (p.apvts.getRawParameterValue (ParamIDs::match)->load() == 0, "starts off"); }
        for (auto& [name, loud] : tracks) for (float down : { 0.0f, -14.0f }) for (float amount : { 0.5f, 1.0f })
        {
            auto in = loud; in.applyGain (dbToGain (down)); const double was = change (in, run (amount, in), 2 * sec, 6 * sec), left = change (in, with (amount, in), 2 * sec, 6 * sec);
            check (std::abs (left) < 1.0, name + " at " + f (top (in)) + " dB, " + f (amount * 100, 0) + "%: " + f (was) + " dB louder becomes " + f (left));
        }
        // A drop after eight quiet seconds, against the same drop with the matching long settled.
        for (float quiet : { 0.02f, 0.1f })
        {
            auto in = make (16 * sec, [&] (int i) { return quiet * std::sin (twoPi * 500 * i / sec); }); for (int c = 0; c < 2; ++c) in.addFrom (c, 8 * sec, tracks[0].second, c, 0, 8 * sec);
            halve = false; const auto whole = run (1, in); halve = true; const auto a = run (1, in), b = with (1, in); juce::String half, all;
            for (int ms : { 0, 5, 10, 20, 30, 50, 100, 200, 500, 1000, 2000, 4000 }) { half << " " << f (change (whole, a, 8 * sec + ms * 48, 240)); all << " " << f (change (whole, b, 8 * sec + ms * 48, 240)); }
            note ("drop over a " + juce::String (juce::roundToInt (gainToDb (quiet))) + " dB pad, turned down 0 5 10 20 30 50 100 200 500 1000 2000 4000 ms in"); note ("  GM off:" + half); note ("  GM on: " + all);
            const double x = change (in, a, 8 * sec, 4800), y = change (in, b, 8 * sec, 4800); check (y > -2.5, "  first 100 ms next to the dry sound: GM off " + f (x) + ", on " + f (y) + " dB");
        }
        const auto tone = sine (200, -30, 3 * sec); double m = 0; for (bool to : { false, true }) { const auto o = run (1, tone, sec, 480, [&] (SuckyProcessor& p, int at) { if (at == 0) on (p, ! to); if (at == 72000) on (p, to); }); for (int i = sec; i < 2 * sec; ++i) m = std::max (m, (double) std::abs (o.getSample (0, i + 2) - 3 * o.getSample (0, i + 1) + 3 * o.getSample (0, i) - o.getSample (0, i - 1))); }
        check (gainToDb ((float) m) < -75, "switching it makes no click (" + f (gainToDb ((float) m)) + ")");
        const auto& s = tracks[1].second; const auto turned = run (0, s, sec, 480, [&] (SuckyProcessor& p, int at) { if (at == 0) on (p, true); if (at >= 3 * sec && at <= 5 * sec) set (p, (float) (at - 3 * sec) / (2 * sec)); }); juce::String way; bool steady = true;
        for (int half = 5; half < 15; ++half) { const double d = change (s, turned, half * sec / 2, sec / 2); way << " " << f (d); steady = steady && std::abs (d) < 1.5; } check (steady, "turning the dial from 0 to 100% keeps the volume, every half second:" + way);
    }

    std::cout << "Left, mid, right\n";
    {
        auto pick = [] (SuckyProcessor& p, int which) { for (int i = 0; i < 3; ++i) p.apvts.getParameter (ParamIDs::parts[i])->setValueNotifyingHost ((which >> i) & 1 ? 1.0f : 0.0f); };
        auto with = [&] (int which, float amount, const Buffer& b, std::function<void (SuckyProcessor&, int)> more = {}) { return run (amount, b, sec, 480, [&] (SuckyProcessor& p, int at) { if (at == 0) { pick (p, which); p.reset(); } if (more) more (p, at); }); };
        auto apart = [] (const Buffer& a, const Buffer& b, float side) { double e = 0; for (int i = sec; i < a.getNumSamples() - 1000; ++i) { const double x = a.getSample (0, i) + side * a.getSample (1, i) - b.getSample (0, i) - side * b.getSample (1, i); e = std::max (e, std::abs (x)); } return gainToDb ((float) e); };
        // Something in the middle, something else at the sides, something only on the left.
        auto in = tracks[1].second; const auto& v = tracks[2].second; for (int i = 0; i < in.getNumSamples(); ++i) { const float mid = 0.2f * in.getSample (0, i), side = 0.1f * v.getSample (0, i); in.setSample (0, i, mid + side + 0.05f * (float) std::sin (twoPi * 900 * i / sec)); in.setSample (1, i, mid - side); }
        const auto flat = with (7, 0, in);
        for (int w = 0; w < 8; ++w) check (apart (with (w, 0, in), flat, 0) < -110 && apart (with (w, 0, in), flat, -1) < -110, "at 0% setting " + juce::String (w) + " changes nothing");
        check (apart (with (0, 1, in), flat, 0) < -110, "all three off: nothing is pulled");
        const auto mid = with (2, 1, in), sides = with (5, 1, in), left = with (1, 1, in), right = with (4, 1, in);
        check (apart (mid, flat, -1) < -110 && apart (mid, flat, 1) > -30, "only M: the sides stay exactly as they were (" + f (apart (mid, flat, -1)) + " dB)");
        check (apart (sides, flat, 1) < -110 && apart (sides, flat, -1) > -30, "only L and R: the middle stays exactly as it was (" + f (apart (sides, flat, 1)) + " dB)");
        auto one = [] (const Buffer& a, const Buffer& b, int c) { float e = 0; for (int i = sec; i < a.getNumSamples() - 1000; ++i) e = std::max (e, std::abs (a.getSample (c, i) - b.getSample (c, i))); return gainToDb (e); };
        check (one (left, flat, 1) < -110 && one (left, flat, 0) > -40, "only L: the right speaker stays as it was"); check (one (right, flat, 0) < -110 && one (right, flat, 1) > -40, "only R: the left speaker stays as it was");
        { const auto whole = with (7, 1, in), same = with (7, 1, in, [&] (SuckyProcessor& p, int at) { if (at == 2 * sec) pick (p, 2); if (at == 2 * sec + 4800) pick (p, 7); });
          double e = 0; for (int i = 6 * sec; i < in.getNumSamples() - 1000; ++i) e = std::max (e, (double) std::abs (whole.getSample (0, i) - same.getSample (0, i))); note ("back to all three after a visit to M: " + f (gainToDb ((float) e)) + " dB apart 4 s later"); }
        // Clicks, on a tone in the middle and one at the sides.
        const auto tones = [] { auto b = sine (200, -30, 3 * sec); for (int i = 0; i < b.getNumSamples(); ++i) { const float s = 0.02f * (float) std::sin (twoPi * 330 * i / sec); b.addSample (0, i, s); b.addSample (1, i, -s); } return b; }();
        double worst = -200; for (int from = 0; from < 8; ++from) for (int to = 0; to < 8; ++to) { const auto o = with (from, 1, tones, [&] (SuckyProcessor& p, int at) { if (at == 72000) pick (p, to); }); double m = 0; for (int i = sec; i < 2 * sec; ++i) m = std::max (m, (double) std::abs (o.getSample (0, i + 2) - 3 * o.getSample (0, i + 1) + 3 * o.getSample (0, i) - o.getSample (0, i - 1))); worst = std::max (worst, gainToDb ((float) m) + 0.0); }
        check (worst < -75, "switching between any two settings makes no click (" + f (worst) + ")");
        for (int w : { 2, 5 }) { halve = false; const auto a = with (w, 1, in); halve = true; const auto b = with (w, 1, in); auto level = [&] (const Buffer& x) { double e = 0; for (int i = 2 * sec; i < 8 * sec - 1000; ++i) { const double y = x.getSample (0, i) + (w == 2 ? 1 : -1) * x.getSample (1, i); e += y * y; } return 10 * std::log10 (e); }; const double all = level (a) - level (flat), half = level (b) - level (flat); check (std::abs (half - all / 2) < 0.9, juce::String (w == 2 ? "mid" : "sides") + " alone: " + f (all) + " dB louder becomes " + f (half)); }
        const auto t = juce::Time::getMillisecondCounterHiRes(); with (2, 1, in); note (f ((juce::Time::getMillisecondCounterHiRes() - t) / 80, 2) + "% of one core with a part off");
    }
    {
        auto play = [] (std::vector<std::pair<float, double>> moves) { CodeWatcher w; bool found = false; for (auto [v, at] : moves) found = w.moved (v, at) || found; return found; };
        auto strokes = [] (int times, double each, double wait) { std::vector<std::pair<float, double>> m { { 0.0f, 0.0 }, { 0.0f, wait } }; double t = wait; for (int k = 0; k < times * 2 - 1; ++k) for (int i = 1; i <= 10; ++i) m.push_back ({ k % 2 ? 1 - i * 0.1f : i * 0.1f, t += each / 10 }); return m; };
        check (play (strokes (3, 1.9, 0)) && play (strokes (3, 1.9, 60)), "the code: up to 100% three times in 9.5 seconds");
        check (! play (strokes (3, 2.1, 0)) && ! play (strokes (2, 0.5, 0)), "not in 10.5 seconds, and not only twice"); { auto m = strokes (3, 1, 0); for (auto& x : m) x.first *= 0.95f; check (! play (m), "not when the dial stops short of 100%"); }
        const auto folder = Secret::folder(); Secret::folder() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("sucky-test"); Secret::forgetForTests();
        SuckyProcessor p; auto* hidden = p.apvts.getParameter (ParamIDs::parts[1]); check (hidden->getName (32) == "??", "hosts don't give the boxes away");
        { SuckyEditor e (p); check (! e.page.mid.isVisible(), "hidden at first"); for (float v : { 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f }) e.page.dial.setValue (v, juce::sendNotificationSync); check (! e.page.mid.isVisible(), "a song moving the dial doesn't open them");
          for (float v : { 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f }) { e.page.dial.setValue (v, juce::sendNotificationSync); e.page.dial.movedByHand(); } check (e.page.isPlaying() && hidden->getName (32) == "Mid", "the code starts the scene"); for (int i = 0; i < 420; ++i) e.page.step (1 / 60.0f); check (! e.page.isPlaying() && e.page.mid.isVisible() && e.page.right.getTransform().isIdentity() && e.page.pinched() == 0 && e.page.dial.getValue() == 0 && p.apvts.getRawParameterValue (ParamIDs::suck)->load() == 0 && ! e.page.dial.locked, "the boxes end up in their place and the dial on 0"); }
        SuckyEditor again (p); check (again.page.mid.isVisible(), "and they stay for good"); Secret::forgetForTests(); Secret::folder() = folder;
    }

    std::cout << "Clicks, rates, blocks\n";
    {
        const auto tone = sine (200, -30, 3 * sec); auto tick = [&] (bool move) { const auto o = run (0.2f, tone, sec, 480, [move] (SuckyProcessor& p, int at) { if (move && at == 72000) set (p, 1); }); double m = 0; for (int i = sec; i < 2 * sec; ++i) m = std::max (m, (double) std::abs (o.getSample (0, i + 2) - 3 * o.getSample (0, i + 1) + 3 * o.getSample (0, i) - o.getSample (0, i - 1))); return gainToDb ((float) m); };
        const double t = tick (true); check (t < -75, "jumping from 20% to 100% makes no click (" + f (t) + ", steady " + f (tick (false)) + ")");
    }
    halve = false; for (double fs : { 44100.0, 96000.0, 192000.0 }) for (int block : { 1, 33, 1024 }) { const auto in = sine (440, -30, 60000, fs); const double up = change (in, run (1, in, fs, block), 40000, 10000); check (std::abs (up - 13.7) < 0.4, f (fs, 0) + " Hz, blocks of " + juce::String (block) + ": +" + f (up)); }
    halve = true;
    {
        SuckyProcessor p; set (p, 1); p.setPlayConfigDetails (1, 1, sec, 512); p.prepareToPlay (sec, 512); Buffer b (1, 512); juce::MidiBuffer midi; int n = 0;
        for (int k = 0; k < 100; ++k) { for (int i = 0; i < 512; ++i) b.setSample (0, i, 0.03f * (float) std::sin (twoPi * 440 * n++ / sec)); p.processBlock (b, midi); } check (gainToDb (b.getMagnitude (0, 512) / 0.03f) > 5, "a mono track works too");
        juce::MemoryBlock kept; p.getStateInformation (kept); SuckyProcessor q; q.setStateInformation (kept.getData(), (int) kept.getSize()); check (q.apvts.getRawParameterValue (ParamIDs::suck)->load() == 1.0f, "the dial is saved with the song");
        set (q, 0.4f); q.apvts.getParameter (ParamIDs::parts[1])->setValueNotifyingHost (0); q.getStateInformation (kept); SuckyProcessor again; again.setStateInformation (kept.getData(), (int) kept.getSize()); check (again.apvts.getRawParameterValue (ParamIDs::parts[1])->load() == 0 && again.apvts.getRawParameterValue (ParamIDs::parts[0])->load() == 1, "and so are the boxes");
        // A song saved with 1.0.0, which knew only the dial.
        juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*juce::parseXML ("<SuckySucky><PARAM id=\"suck\" value=\"0.7\"/></SuckySucky>"), old); again.setStateInformation (old.getData(), (int) old.getSize());
        check (std::abs (again.apvts.getRawParameterValue (ParamIDs::suck)->load() - 0.7f) < 1e-6f && again.apvts.getRawParameterValue (ParamIDs::match)->load() == 0 && again.apvts.getRawParameterValue (ParamIDs::parts[1])->load() == 1, "a song made with 1.0.0 opens with everything on and GM off");
    }
    { const auto t = juce::Time::getMillisecondCounterHiRes(); run (1, tracks[0].second); const double pc = (juce::Time::getMillisecondCounterHiRes() - t) / 80.0; check (pc < 5, f (pc, 2) + "% of one core at 48 kHz"); }
}

void film (const juce::File& folder)      // the code and what it opens, 60 frames a second
{
    folder.createDirectory(); Secret::folder() = folder.getChildFile ("none"); Secret::forgetForTests();
    SuckyProcessor p; std::unique_ptr<juce::AudioProcessorEditor> made (p.createEditor()); auto& e = *dynamic_cast<SuckyEditor*> (made.get());
    juce::JPEGImageFormat jpeg; jpeg.setQuality (0.95f); int n = 0;
    auto frame = [&] { e.page.step (1 / 60.0f); juce::FileOutputStream out (folder.getChildFile (juce::String (n++).paddedLeft ('0', 4) + ".jpg")); jpeg.writeImageToStream (e.createComponentSnapshot (e.getLocalBounds(), true, 2), out); };
    auto wait = [&] (int frames) { while (--frames >= 0) frame(); };
    wait (25); for (int k = 0; k < 5; ++k) for (int i = 1; i <= 33; ++i) { const float u = i / 33.0f, v = u * u * (3 - 2 * u); e.page.dial.setValue (k % 2 ? 1 - v : v, juce::sendNotificationSync); frame(); }
    e.page.playScene(); wait (330); Secret::forgetForTests();
}

void pictures (const juce::File& folder)
{
    folder.createDirectory();
    SuckyProcessor p; std::unique_ptr<juce::AudioProcessorEditor> made (p.createEditor()); auto& e = *dynamic_cast<SuckyEditor*> (made.get());
    auto save = [&] (const juce::String& name, juce::Rectangle<int> area = { 500, 500 }, float scale = 2) { juce::FileOutputStream out (folder.getChildFile (name + ".png")); out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (e.createComponentSnapshot (area, true, scale), out); };
    for (float v : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        e.page.dial.setValue (v, juce::sendNotificationSync); e.page.settle();
        const auto t = juce::Time::getMillisecondCounterHiRes(); save (juce::String (juce::roundToInt (v * 100)).paddedLeft ('0', 3)); note ("picture at " + f (v * 100, 0) + "%: " + f (juce::Time::getMillisecondCounterHiRes() - t) + " ms with saving");
    }
    e.page.dial.setValue (0, juce::sendNotificationSync); e.page.settle(); e.page.showBoxes(); save ("boxes"); save ("boxes-on", { 380, 410, 120, 90 }, 6); e.page.mid.setToggleState (false, juce::sendNotificationSync); save ("boxes-sides", { 380, 410, 120, 90 }, 6); e.page.mid.setToggleState (true, juce::sendNotificationSync);
    e.page.left.setToggleState (false, juce::sendNotificationSync); e.page.right.setToggleState (false, juce::sendNotificationSync); save ("boxes-mid", { 380, 410, 120, 90 }, 6); e.page.dial.setValue (1, juce::sendNotificationSync); e.page.settle();
    { const auto folder2 = Secret::folder(); Secret::folder() = folder.getChildFile ("none"); Secret::forgetForTests(); e.page.dial.setValue (0, juce::sendNotificationSync); e.page.settle(); for (auto* b : { &e.page.left, &e.page.mid, &e.page.right }) { b->setToggleState (true, juce::sendNotificationSync); b->setVisible (false); }
      save ("info"); e.page.info.hover (true); save ("info-before"); Secret::setFound(); e.page.showBoxes(); save ("info-after"); e.page.info.hover (false); save ("gm-off"); save ("gm-off-close", { 20, 400, 120, 60 }, 6); e.page.match.setToggleState (true, juce::dontSendNotification); save ("gm-on"); save ("gm-on-close", { 20, 400, 120, 60 }, 6); e.page.match.hover (true); save ("gm-note"); e.page.match.hover (false); Secret::forgetForTests(); Secret::folder() = folder2; e.page.dial.setValue (1, juce::sendNotificationSync); e.page.settle(); }
    { Pinch q; q.load (juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize)); juce::Image a, b; const auto t = juce::Time::getMillisecondCounterHiRes(); for (int i = 0; i < 10; ++i) q.draw (0.7f, 520, a, b); note ("moving the logo: " + f ((juce::Time::getMillisecondCounterHiRes() - t) / 10) + " ms a frame"); }
    e.page.dial.setValue (0, juce::sendNotificationSync); float lowest = 1; for (int i = 0; i < 90; ++i) { e.page.step (1 / 60.0f); lowest = std::min (lowest, e.page.pinched()); }
    check (e.page.pinched() == 0 && lowest < 0 && lowest > -0.2f, "let go, it springs back flat with a small wobble");
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) sound();
    if (argc > 2 && juce::String (argv[2]) == "film") film (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    else if (argc > 1) pictures (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    std::cout << (failures ? juce::String (failures) + " FAILED" : juce::String ("All good")) << std::endl;
    return failures ? 1 : 0;
}
