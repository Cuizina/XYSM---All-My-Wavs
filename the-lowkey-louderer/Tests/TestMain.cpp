// Offline checks for The Lowkey Louderer: runs audio through the plug-in, measures it, times it,
// and renders pictures of the window. Build with -DLOWKEY_TESTS=ON.
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
using Buffer = juce::AudioBuffer<float>;
constexpr double twoPi = juce::MathConstants<double>::twoPi;
constexpr int sec = 48000;
int failures = 0;

void check (bool ok, const juce::String& what) { std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl; if (! ok) ++failures; }
void note (const juce::String& what) { std::cout << "        " << what << std::endl; }
juce::String f (double v, int d = 1) { return juce::String (v, d); }

void set (LowkeyProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
void apply (LowkeyProcessor& p, const Settings& s)
{
    using namespace ParamIDs;
    set (p, input, s.input); set (p, lift, s.lift); set (p, liftOn, s.liftOn); set (p, ceiling, s.ceiling);
    set (p, hard, s.hard); set (p, limitOn, s.limitOn); set (p, output, s.output); set (p, push, s.push);
}
Settings off() { Settings s; s.liftOn = s.limitOn = false; return s; }
Settings onlyLift (float amount) { auto s = off(); s.liftOn = true; s.lift = amount; return s; }
Settings onlyLimit (float push, float hard) { auto s = off(); s.limitOn = true; s.input = push; s.hard = hard; return s; }

struct Result { Buffer out; int latency; float louder, peak; };
Result run (const Settings& s, const Buffer& in, double fs = sec, int block = 512, std::function<void (LowkeyProcessor&, int)> during = {})
{
    LowkeyProcessor p;
    apply (p, s);
    p.setPlayConfigDetails (2, 2, fs, block);
    p.prepareToPlay (fs, block);
    const int late = p.getLatencySamples();
    Buffer b (2, in.getNumSamples() + late); b.clear();
    for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, 0, in.getNumSamples());
    juce::MidiBuffer midi;
    for (int at = 0; at < b.getNumSamples(); at += block)
    {
        if (during) during (p, at);
        Buffer view (b.getArrayOfWritePointers(), 2, at, juce::jmin (block, b.getNumSamples() - at));
        p.processBlock (view, midi);
    }
    Buffer out (2, in.getNumSamples());
    for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, b, c, late, in.getNumSamples());
    return { out, late, p.louder, p.peak };
}

Buffer make (int n, std::function<float (int)> g) { Buffer b (2, n); for (int i = 0; i < n; ++i) { const float v = g (i); b.setSample (0, i, v); b.setSample (1, i, v); } return b; }
Buffer sine (double hz, float level, int n = 2 * sec, double fs = sec) { return make (n, [=] (int i) { return level * (float) std::sin (twoPi * hz * i / fs); }); }

// A rough trap beat: kick, snare, hats, 808, a pad and a buzzy lead. Peaks at -1 dB.
Buffer beat (int n, bool drums = true, bool bass = true, bool music = true, bool scale = true)
{
    juce::Random r (4); Buffer b (2, n); double p808 = 0, lead = 0; float hp = 0, last = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / (double) sec, step = std::fmod (t, 0.5), bar = std::fmod (t, 2.0);
        const int q = (int) (bar / 0.5);
        const float noise = r.nextFloat() * 2 - 1; hp = 0.7f * (hp + noise - last); last = noise;
        double d = 0;
        if (q == 0 || q == 2) d += 0.9 * std::sin (twoPi * (48 * step + 9 * (1 - std::exp (-step * 30)) / 3)) * std::exp (-step * 9) + 0.5 * noise * std::exp (-step * 900);
        if (q == 1 || q == 3) d += (0.65 * noise + 0.5 * std::sin (twoPi * 190 * step)) * std::exp (-step * 20);
        d += 0.22 * hp * std::exp (-std::fmod (t, 0.125) * 55);
        p808 += (bar < 1 ? 43.65 : 51.9) / sec;
        const double low = 0.55 * std::sin (twoPi * p808) * std::exp (-std::fmod (t, 1.0) * 0.9);
        lead += 220.0 * (1 + 0.003 * std::sin (twoPi * 5 * t)) / sec;
        double m = 0; for (int h = 1; h < 24; ++h) m += std::sin (twoPi * lead * h) / h * 0.09;
        const double wide = 0.06 * std::sin (twoPi * 329.6 * t) + 0.06 * std::sin (twoPi * 415.3 * t);
        const double mid = (drums ? d : 0) + (bass ? low : 0) + (music ? m : 0);
        b.setSample (0, i, (float) (mid + (music ? wide : 0))); b.setSample (1, i, (float) (mid - (music ? wide : 0)));
    }
    if (scale) b.applyGain (dbToGain (-1) / b.getMagnitude (0, n));
    return b;
}

double loudness (const Buffer& b) { Loudness l; l.prepare (sec); for (int i = 0; i < b.getNumSamples(); ++i) { float x[2] = { b.getSample (0, i), b.getSample (1, i) }; l.add (x, 2); } return l.whole; }

double truePeakDb (const Buffer& b)     // 16x, windowed sinc
{
    double most = 0; const int half = 24;
    for (int c = 0; c < 2; ++c) for (int i = half; i < b.getNumSamples() - half; ++i)
    {
        if (std::abs (b.getSample (c, i)) < 0.6f * b.getMagnitude (c, i - 2, 5) || std::abs (b.getSample (c, i)) < 0.5f * (float) most) continue;
        for (int p = 0; p < 16; ++p)
        {
            double y = 0;
            for (int k = -half + 1; k <= half; ++k) { const double t = k - p / 16.0; y += b.getSample (c, i + k) * (std::abs (t) < 1e-9 ? 1.0 : std::sin (twoPi / 2 * t) / (twoPi / 2 * t)) * (0.5 + 0.5 * std::cos (twoPi / 2 * t / (half + 1))); }
            most = std::max (most, std::abs (y));
        }
    }
    return 20 * std::log10 (most + 1e-12);
}

std::vector<double> spectrum (const Buffer& b, int from, int order = 15, int ch = 0)
{
    const int n = 1 << order; juce::dsp::FFT fft (order); std::vector<float> d ((size_t) n * 2, 0.0f);
    for (int i = 0; i < n; ++i) { const double u = twoPi * i / n; d[(size_t) i] = b.getSample (ch, from + i) * (float) (0.35875 - 0.48829 * std::cos (u) + 0.14128 * std::cos (2 * u) - 0.01168 * std::cos (3 * u)); }
    fft.performFrequencyOnlyForwardTransform (d.data());
    std::vector<double> e ((size_t) n / 2); for (int i = 0; i < n / 2; ++i) e[(size_t) i] = (double) d[(size_t) i] * d[(size_t) i]; return e;
}
double thdDb (const Buffer& b, double hz)
{
    auto e = spectrum (b, sec / 2); const double bin = sec / 32768.0; double tone = 0, rest = 0;
    for (size_t i = 4; i < e.size(); ++i) (std::abs ((double) i * bin - hz) < 6 * bin ? tone : rest) += e[i];
    return 10 * std::log10 (rest / tone + 1e-30);
}
double worstDifference (const Buffer& a, const Buffer& b, int from = 4800) { double m = 0; for (int c = 0; c < 2; ++c) for (int i = from; i < a.getNumSamples() - from; ++i) m = std::max (m, (double) std::abs (a.getSample (c, i) - b.getSample (c, i))); return 20 * std::log10 (m + 1e-12); }
double change (const Buffer& a, const Buffer& b, int from, int n) { return gainToDb (b.getRMSLevel (0, from, n) / a.getRMSLevel (0, from, n)); }

void sound()
{
    const auto song = beat (8 * sec);
    std::cout << "Clean path\n";
    { const auto r = run (off(), song); check (worstDifference (r.out, song) < -120, "everything off is bit-exact, latency " + juce::String (r.latency) + " samples"); }
    { auto s = onlyLift (0); check (worstDifference (run (s, song).out, song) < -120, "so is Lift at 0"); }
    { auto quiet = song; quiet.applyGain (dbToGain (-4)); check (worstDifference (run ({}, quiet).out, quiet) < -120, "a new instance leaves a mix that peaks at -5 alone"); }
    {
        Settings s; s.lift = 6; s.input = 4; const auto full = run (s, song); s.output = -6; auto low = run (s, song).out; low.applyGain (dbToGain (6)); check (worstDifference (low, full.out) < -100, "output turns the finished sound down by exactly that much");
        const double up = loudness (full.out) - loudness (song) - 4; check (std::abs (full.louder - up) < 0.7, "the box says how much louder it got, without the input (" + f (full.louder) + ", measured " + f (up) + ")");
    }

    std::cout << "Lift\n";
    for (double hz : { 60.0, 300.0, 1500.0, 9000.0 })
    {
        juce::String all; double last = 1; bool falling = true, right = true;
        for (float db : { -30.0f, -20.0f, -10.0f, -1.0f })
        {
            const auto in = sine (hz, dbToGain (db)); const double up = change (in, run (onlyLift (6), in).out, sec, sec / 2);
            all << " " << f (up); if (db > -29) falling = falling && up <= last + 0.05; else right = up > 4 && up < 6.3;
            if (db > -2) right = right && up < 0.3 + (hz > 1000 ? 0.4 : 0); last = up;
        }
        check (falling && right, "+6 on a " + f (hz, 0) + " Hz tone at -30 -20 -10 -1 dB lifts it" + all);
    }
    {
        const auto hiss = sine (6000, dbToGain (-78)); auto both = sine (100, dbToGain (-20)); for (int c = 0; c < 2; ++c) both.addFrom (c, 0, hiss, c, 0, both.getNumSamples());
        check (change (hiss, run (onlyLift (12), hiss).out, sec, sec / 2) < 0.1, "what is close to silence stays down");
        auto high = [] (const Buffer& b) { const auto e = spectrum (b, sec / 2); double sum = 0; for (size_t i = 4090; i < 4103; ++i) sum += e[i]; return 10 * std::log10 (sum); };
        const double up = high (run (onlyLift (12), both).out) - high (both); check (up < 1.5, "and nearly stays down under a bass note that is lifted (" + f (up, 2) + " dB)");
    }
    for (float db : { -6.0f, -18.0f }) for (double hz : { 45.0, 997.0 }) { const double t = thdDb (run (onlyLift (12), sine (hz, dbToGain (db))).out, hz); check (t < -75, "no harmonics on " + f (hz, 0) + " Hz at " + f (db, 0) + " dB, +12: " + f (t) + " dB"); }
    for (float amount : { 3.0f, 6.0f, 12.0f })
    {
        const auto o = run (onlyLift (amount), song).out; auto hot = [] (const Buffer& b) { return gainToDb (b.getMagnitude (0, b.getNumSamples())); };
        check (loudness (o) > loudness (song) + amount * 0.1 && hot (o) < hot (song) + 1.2, "beat, +" + f (amount, 0) + ": " + f (loudness (song)) + " to " + f (loudness (o)) + " LUFS, peak " + f (hot (song)) + " to " + f (hot (o)) + " dB");
    }
    {   // A hit out of a quiet part must come through at its own level, from its very first wave.
        auto hit = make (3 * sec, [] (int i) { const double t = i / (double) sec; return (float) (0.02 * std::sin (twoPi * 400 * t) + (t > 2 ? 0.8 * std::sin (twoPi * 180 * (t - 2)) * std::exp (-(t - 2) * 12) : 0)); });
        const auto o = run (onlyLift (12), hit).out; const double first = gainToDb (o.getMagnitude (0, 2 * sec, 200) / hit.getMagnitude (0, 2 * sec, 200)), quiet = change (hit, o, sec, sec / 2);
        check (std::abs (first) < 0.8 && quiet > 9, "a hit after a quiet part keeps its level (" + f (first, 2) + " dB) while the quiet part is lifted " + f (quiet) + " dB");
    }

    for (float hard : { 0.0f, 1.0f })
    {
        auto s = onlyLift (12); s.hard = hard; const juce::String name (hard > 0 ? "Hard" : "Soft"); double worst = -200;
        for (float db : { -6.0f, -18.0f }) for (double hz : { 35.0, 60.0, 200.0, 997.0 }) worst = std::max (worst, thdDb (run (s, sine (hz, dbToGain (db))).out, hz));
        check (worst < -70, name + " adds no harmonics either, down to 35 Hz: " + f (worst) + " dB");
        const auto o = run (s, song).out; check (o.getMagnitude (0, o.getNumSamples()) < dbToGain (0.5f), name + ": beat at +12 is " + f (loudness (o)) + " LUFS, peak " + f (gainToDb (o.getMagnitude (0, o.getNumSamples()))));
    }
    {   // How long after a hit the quiet sound under it is 6 dB up again.
        auto hit = make (4 * sec, [] (int i) { const double t = i / (double) sec; return (float) (0.02 * std::sin (twoPi * 1000 * t) + (t > 2 && t < 2.05 ? 0.8 * std::sin (twoPi * 180 * (t - 2)) : 0)); });
        auto back = [&] (float hard) { auto s = onlyLift (12); s.hard = hard; const auto o = run (s, hit).out; int at = 2 * sec + 2640; while (at < 4 * sec - 960 && change (hit, o, at, 480) < 6) at += 48; return (at - 2 * sec - 2400) / 48.0; };
        const double soft = back (0), middle = back (0.3f), hard = back (1); check (soft > middle * 1.3 && middle > hard * 1.8, "after a hit the lift is back in " + f (soft, 0) + " ms at Soft, " + f (middle, 0) + " where it starts, " + f (hard, 0) + " at Hard");
    }

    std::cout << "Limit\n";
    for (float push : { 3.0f, 6.0f, 12.0f }) for (float hard : { 0.0f, 0.5f, 1.0f })
    {
        const auto o = run (onlyLimit (push, hard), song).out;
        check (truePeakDb (o) <= -0.95, "+" + f (push, 0) + " in, " + f (hard * 100, 0) + "% hard: true peak " + f (truePeakDb (o), 2) + ", " + f (loudness (o)) + " LUFS");
    }
    for (float hard : { 0.0f, 1.0f }) for (double hz : { 45.0, 100.0, 997.0, 5003.0 }) { const double t = thdDb (run (onlyLimit (12, hard), sine (hz, 0.9f)).out, hz); check (t < -65, juce::String (hard > 0 ? "Hard" : "Soft") + ", +12 in, " + f (hz, 0) + " Hz stays clean: " + f (t) + " dB"); }
    { juce::Random r (2); auto noise = make (3 * sec, [&r] (int i) { return (i / 4800) % 3 == 0 ? r.nextFloat() * 2 - 1 : 0.05f * (r.nextFloat() - 0.5f); }); const double t = truePeakDb (run (onlyLimit (12, 1), noise).out); check (t <= -0.7, "worst case, bursts of noise: true peak " + f (t, 2)); }
    {
        auto left = song; left.applyGain (1, 0, left.getNumSamples(), 0.15f); const auto o = run (onlyLimit (8, 1), left).out; auto want = left; want.applyGain (dbToGain (8)); double most = 0;
        for (int i = 4800; i < o.getNumSamples() - 4800; ++i) most = std::max (most, (double) std::abs (o.getSample (1, i) - want.getSample (1, i)));
        check (gainToDb ((float) most) < -80, "limiting the left leaves the right alone");
    }

    {
        auto s = onlyLimit (0, 0.5f); s.push = 8; const auto o = run (s, song); check (worstDifference (o.out, run (onlyLimit (8, 0.5f), song).out) < -100, "its gain pushes into the line just as the input does");
        check (truePeakDb (o.out) <= -0.95 && o.louder > 2, "stays under it, and counts in the box (" + f (o.louder) + ")");
        s.limitOn = false; check (worstDifference (run (s, song).out, song) < -120, "and is out of the way when Limit is off");
        for (float hard : { 0.0f, 1.0f }) { Settings all; all.input = 18; all.lift = 12; all.push = 12; all.hard = hard; const double t = truePeakDb (run (all, song).out); check (t < -0.7, "everything all the way up, " + juce::String (hard > 0 ? "Hard" : "Soft") + ": true peak " + f (t, 2)); }
    }

    std::cout << "Peak meter\n";
    {
        const auto o = run (onlyLimit (6, 1), song); check (std::abs (gainToDb (o.peak) - truePeakDb (o.out)) < 0.1 && o.peak < 1, "with Limit on it reads " + f (gainToDb (o.peak), 2) + " (measured " + f (truePeakDb (o.out), 2) + ") and stays out of the red");
        auto s = off(); s.input = 3; const auto loud = run (s, song); check (loud.peak > 1 && std::abs (gainToDb (loud.peak) - truePeakDb (loud.out)) < 0.1, "with Limit off and too much input it goes red (" + f (gainToDb (loud.peak), 2) + ")");
        s.output = -6; check (run (s, song).peak < 1, "and turning the output down clears that");
        const auto tricky = make (sec, [] (int i) { return 0.98f * (float) std::sin (twoPi * 0.25 * i + twoPi / 8) * 1.4142f; }); check (tricky.getMagnitude (0, sec) < 1 && run (off(), tricky).peak > 1.2f, "peaks that fall between the samples count too");
        LowkeyProcessor p; apply (p, off()); p.setPlayConfigDetails (2, 2, sec, 512); p.prepareToPlay (sec, 512); Buffer b (2, 512); juce::MidiBuffer midi;
        for (int k = 0; k < 10; ++k) { b.clear(); if (k == 1) b.setSample (0, 100, 1.5f); p.processBlock (b, midi); } const bool stays = p.peak > 1.4f; p.restartPeak(); b.clear(); p.processBlock (b, midi); check (stays && p.peak == 0, "red stays until a click clears it");
    }

    std::cout << "Clicks\n";
    {
        // A steady low tone: anything switched while it plays must not leave a tick up high.
        auto tone = sine (200, 0.3f, 3 * sec); Settings s; s.lift = 9; s.input = 6; s.ceiling = -3; s.push = 4;
        auto tick = [&] (const char* id) { auto o = run (s, tone, sec, 480, [id] (LowkeyProcessor& p, int at) { if (id != nullptr && at == 72000) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->getValue() > 0.5f ? 0.0f : 1.0f); } }).out; double m = 0; for (int i = sec; i < 2 * sec; ++i) m = std::max (m, (double) std::abs (o.getSample (0, i + 2) - 3 * o.getSample (0, i + 1) + 3 * o.getSample (0, i) - o.getSample (0, i - 1))); return gainToDb ((float) m); };
        note ("steady " + f (tick (nullptr)));
        for (auto* id : { ParamIDs::liftOn, ParamIDs::lift, ParamIDs::limitOn, ParamIDs::hard, ParamIDs::push }) { const double t = tick (id); check (t < -60, juce::String (id) + " " + f (t)); }
    }

    std::cout << "Rates and blocks\n";
    for (double fs : { 44100.0, 88200.0, 96000.0, 192000.0 }) for (int block : { 1, 33, 1024 })
    {
        Settings s; s.lift = 6; s.input = 6; const auto o = run (s, sine (440, 0.8f, 40000, fs), fs, block).out;
        const float m = o.getMagnitude (0, 40000); check (m > 0.5f && m <= dbToGain (-1) + 0.001f, f (fs, 0) + " Hz, blocks of " + juce::String (block) + ": peak " + f (gainToDb (m), 2));
    }
    {
        LowkeyProcessor p; Settings s; s.lift = 6; apply (p, s); p.setPlayConfigDetails (1, 1, sec, 512); p.prepareToPlay (sec, 512); Buffer b (1, 512); juce::MidiBuffer midi; float most = 0; int n = 0;
        for (int k = 0; k < 100; ++k) { for (int i = 0; i < 512; ++i) b.setSample (0, i, 0.03f * (float) std::sin (twoPi * 440 * n++ / sec)); p.processBlock (b, midi); most = b.getMagnitude (0, 512); } check (gainToDb (most / 0.03f) > 4, "a mono track works too");
    }
    { Settings s; s.lift = 6; s.input = 6; const auto t = juce::Time::getMillisecondCounterHiRes(); run (s, song); const double pc = (juce::Time::getMillisecondCounterHiRes() - t) / 80.0; check (pc < 10, f (pc, 2) + "% of one core at 48 kHz"); }
}

// Clicks and drags on the window itself, and what is saved with the song.
void hands()
{
    std::cout << "Window\n";
    LowkeyProcessor p; std::unique_ptr<juce::AudioProcessorEditor> made (p.createEditor()); auto& e = *dynamic_cast<LowkeyEditor*> (made.get());
    e.setSize (LowkeyEditor::designWidth, LowkeyEditor::designHeight);
    auto source = juce::Desktop::getInstance().getMainMouseSource(); const auto now = juce::Time::getCurrentTime();
    auto event = [&] (juce::Component& c, juce::Point<float> at, juce::Point<float> from) { return juce::MouseEvent (source, at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &c, &c, now, from, now, 1, at != from); };
    auto drag = [&] (juce::Component& c, juce::Point<float> from, juce::Point<float> by)        // on the page, in ten steps
    {
        auto local = [&] (juce::Point<float> q) { return c.getLocalPoint (&e.page, q); }; const auto down = local (from); c.mouseDown (event (c, down, down));
        if (! by.isOrigin()) for (int i = 1; i <= 10; ++i) { const auto at = local (from + by * (0.1f * (float) i)); c.mouseDrag (event (c, at, at - by * (0.1f * (float) i))); e.step (0); }
        const auto end = local (from + by); c.mouseUp (event (c, end, end)); e.step (0);
    };
    auto twice = [&] (juce::Component& c, juce::Point<float> at) { const auto q = c.getLocalPoint (&e.page, at); c.mouseDoubleClick (event (c, q, q)); e.step (0); };
    auto edge = [&] { return juce::Point<float> ((float) e.lift.getRight() - 3, 400); };
    auto limitEdge = [&] { return juce::Point<float> ((float) (e.limit.getX() + e.limit.inset) + 2, 400); };
    auto tiled = [&] { return e.lift.getWidth() + e.limit.getWidth() == 888; };
    auto apart = [&] { return e.lift.head.getRight() < e.limit.head.getX() && e.limit.head.getRight() <= 967; };

    check (std::abs (e.lift.graph().getWidth() - e.limit.graph().getWidth()) < 1, "both graphs start equally wide");
    drag (e.lift, edge(), { 60, 0 }); check (e.lift.getWidth() == 500 && tiled(), "the edge between them widens Lift");
    drag (e.limit, limitEdge(), { -900, 0 }); check (e.lift.getWidth() == 300 && tiled() && apart(), "or Limit, while both still fit");
    twice (e.limit, limitEdge()); check (e.lift.getWidth() == 440, "a double-click puts it back");
    drag (e.lift, { 78 + 64 + 15, 500 }, { 0, -90 }); check (std::abs (p.stretch[0] - 2) < 0.05f && p.stretch[1] == 1.0f, "dragging the scale up makes that wave longer");
    twice (e.lift, { 78 + 64 + 15, 500 }); check (p.stretch[0] == 1.0f, "and a double-click puts it back");
    for (auto* s : { &e.lift, &e.limit })
    {
        auto& other = s == &e.lift ? e.limit : e.lift; auto name = [&] { return s->head.getPosition().toFloat() + juce::Point<float> (20, 30); };
        drag (s->head, name(), {}); check (p.folded[s->which] && s->getWidth() > 300 && apart(), "a click on the name puts the graph away, its space stays");
        drag (other, s == &e.lift ? limitEdge() : edge(), {}); check (other.getWidth() == 888 && apart(), "a click on the other graph's edge takes the space");
        juce::MemoryBlock kin; p.getStateInformation (kin); LowkeyProcessor q; q.setStateInformation (kin.getData(), (int) kin.getSize()); check (q.folded[s->which] && q.width[other.which] == 888.0f, "which is saved with the song");
        drag (s->head, name(), {}); check (! p.folded[s->which] && e.lift.getWidth() == 440 && apart(), "and another click brings it back");
    }
    {
        auto on = [&] (StageView& s) { return e.page.getLocalArea (s.amount.get(), s.amount->getLocalBounds()); }; const auto a = on (e.lift), b = on (e.limit);
        check (a.getBottom() == e.page.getLocalArea (&e.input.gain, e.input.gain.getLocalBounds()).getBottom() && a.getHeight() == 220 && b.getY() == a.getY() && b.getHeight() == a.getHeight(), "Lift's and Limit's sliders are the same size, and end level with the input");
        check (a.getCentreX() - 78 == 28 && b.getCentreX() * 2 == e.lift.getRight() * 2 + 72, "and Limit's stands halfway between the graphs");
    }
    {
        auto middle = [&] { const auto b = e.page.getLocalArea (&e.feel, e.feel.slider.getBounds()); return b.getX() + b.getRight(); };       // twice, to stay whole
        auto line = [&] { return 2 * (e.lift.getRight() + e.limit.inset / 2); };
        check (middle() == line() && e.feel.slider.getWidth() == 214, "the Soft to Hard slider is exactly half under each graph");
        p.width[0] = 520; p.width[1] = 368; e.step (0); check (middle() == line(), "and follows the line between them");
    }
    for (float w = 300; w <= 588; w += 6) { p.width[0] = w; p.width[1] = 888 - w; e.step (0); if (! apart()) { check (false, "names overlap at " + f (w)); break; } }
}

void pictures (const juce::File& folder)
{
    folder.createDirectory();
    const auto song = beat (8 * sec); auto part = song;     // the second half of every four seconds is quieter, as in a breakdown
    for (int i = 0; i < part.getNumSamples(); ++i) { const double t = std::fmod (i / (double) sec + 0.6, 4.0); if (t > 2.4) part.applyGain (i, 1, 0.3f); }
    auto snap = [&] (const juce::String& name, const Settings& s, float scale, std::function<void (LowkeyProcessor&, LowkeyEditor&)> then = {})
    {
        LowkeyProcessor p; apply (p, s); p.setPlayConfigDetails (2, 2, sec, 480); p.prepareToPlay (sec, 480);
        std::unique_ptr<juce::AudioProcessorEditor> made (p.createEditor()); auto& e = *dynamic_cast<LowkeyEditor*> (made.get()); e.setSize (LowkeyEditor::designWidth, LowkeyEditor::designHeight);
        auto b = part; juce::MidiBuffer midi;
        for (int at = 0; at < b.getNumSamples(); at += 480) { Buffer view (b.getArrayOfWritePointers(), 2, at, 480); p.processBlock (view, midi); e.step (0.01); }
        if (then) then (p, e);
        e.step (0);
        e.createComponentSnapshot (e.getLocalBounds(), true, scale);        // the background is drawn once and kept
        const auto t = juce::Time::getMillisecondCounterHiRes(); auto image = e.createComponentSnapshot (e.getLocalBounds(), true, scale);
        note (name + ": full repaint " + f (juce::Time::getMillisecondCounterHiRes() - t) + " ms");
        auto file = folder.getChildFile (name + ".png"); file.deleteFile(); juce::FileOutputStream out (file); juce::PNGImageFormat().writeImageToStream (image, out);
    };
    Settings s; s.lift = 0; s.input = 2; s.push = 3; snap ("lift-0", s, 2); s.lift = 6; snap ("all-on", s, 2); s.lift = 12; snap ("lift-12", s, 2); s.lift = 6;
    snap ("info", s, 2, [] (LowkeyProcessor&, LowkeyEditor& e) { e.lift.card.setVisible (true); e.limit.card.setVisible (true); });
    snap ("lift-away", s, 2, [] (LowkeyProcessor& p, LowkeyEditor&) { p.folded[0] = true; p.width[0] = 0; p.width[1] = 888; });
    snap ("limit-away", s, 2, [] (LowkeyProcessor& p, LowkeyEditor&) { p.folded[1] = true; p.width[1] = 0; p.width[0] = 888; });
    snap ("narrow", s, 2, [] (LowkeyProcessor& p, LowkeyEditor&) { p.width[0] = 300; p.width[1] = 588; p.stretch[1] = 3; });
    s.limitOn = false; snap ("limit-off", s, 1); snap ("red", s, 2); snap ("new", {}, 1);
}
}

// With no arguments: the sound and window checks. With a folder: pictures too. `pictures` after it: only pictures.
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { sound(); hands(); }
    if (argc > 1) pictures (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    std::cout << (failures ? juce::String (failures) + " FAILED" : juce::String ("All good")) << std::endl;
    return failures ? 1 : 0;
}
