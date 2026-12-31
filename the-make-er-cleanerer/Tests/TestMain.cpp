// Offline checks for The Make 'Er Cleanerer: runs audio through the plug-in, measures it, times it,
// and renders pictures of the window. Build with -DCLEANERER_TESTS=ON.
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

BandSettings band (float freq, int kind, float range, float threshold = -20, int mode = dynamic)
{
    BandSettings b; b.used = true; b.freq = freq; b.kind = kind; b.range = range; b.threshold = threshold; b.autoThreshold = false; b.mode = mode; return b;
}
Settings one (const BandSettings& b) { Settings s; s.bands[0] = b; return s; }
Settings preset (int i) { Settings s; for (int b = 0; b < bandCount; ++b) s.bands[b] = presets[i].bands[b]; return s; }

void set (CleanerProcessor& p, const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
void apply (CleanerProcessor& p, const Settings& s)
{
    using namespace ParamIDs;
    set (p, input, s.input); set (p, mix, s.mix); set (p, output, s.output); set (p, difference, s.difference ? 1.0f : 0.0f);
    for (int i = 0; i < bandCount; ++i)
    {
        const auto& b = s.bands[i];
        const std::pair<const char*, float> all[] { { used, b.used }, { on, b.on }, { freq, b.freq }, { gain, b.gain }, { range, b.range }, { width, b.width }, { threshold, b.threshold }, { autoThreshold, b.autoThreshold }, { attack, b.attack },
            { autoAttack, b.autoAttack }, { release, b.release }, { autoRelease, b.autoRelease }, { mode, (float) b.mode }, { channel, (float) b.channel }, { kind, (float) b.kind }, { sharp, b.sharp }, { sidechain, b.sidechain } };
        for (auto [id, v] : all) set (p, idOf (i, id), v);
    }
}

using During = std::function<void (CleanerProcessor&, int)>;
void feed (CleanerProcessor& p, Buffer& b, int block, const During& during = {})
{
    juce::MidiBuffer midi;
    for (int at = 0; at < b.getNumSamples(); at += block) { if (during) during (p, at); Buffer view (b.getArrayOfWritePointers(), b.getNumChannels(), at, juce::jmin (block, b.getNumSamples() - at)); p.processBlock (view, midi); }
}
struct Result { Buffer out; int latency; float change, level, threshold; };
Result run (const Settings& s, const Buffer& in, double fs = sec, int block = 512, const During& during = {})
{
    CleanerProcessor p; apply (p, s); const int ch = in.getNumChannels();
    p.setPlayConfigDetails (ch, ch, fs, block); p.prepareToPlay (fs, block);
    const int late = p.getLatencySamples(); Buffer b (ch, in.getNumSamples() + late); b.clear();
    for (int c = 0; c < ch; ++c) b.copyFrom (c, 0, in, c, 0, in.getNumSamples());
    feed (p, b, block, during);
    Buffer out (ch, in.getNumSamples()); for (int c = 0; c < ch; ++c) out.copyFrom (c, 0, b, c, late, in.getNumSamples());
    return { out, late, p.live[0].change, p.live[0].level, p.live[0].threshold };
}


// The same with another track on the sidechain.
Result run (const Settings& s, const Buffer& in, const Buffer& other, int block = 480)
{
    CleanerProcessor p; apply (p, s); const int ch = in.getNumChannels(), more = other.getNumChannels(), n = in.getNumSamples();
    juce::AudioProcessor::BusesLayout l; l.inputBuses.add (juce::AudioChannelSet::canonicalChannelSet (ch)); l.inputBuses.add (juce::AudioChannelSet::canonicalChannelSet (more)); l.outputBuses.add (juce::AudioChannelSet::canonicalChannelSet (ch));
    if (! p.setBusesLayout (l)) { check (false, "the sidechain can be switched on"); return { in, 0, 0, 0, 0 }; }
    p.setRateAndBufferSizeDetails (sec, block); p.prepareToPlay (sec, block); const int late = p.getLatencySamples();
    Buffer b (ch + more, n + late); b.clear(); for (int c = 0; c < ch + more; ++c) b.copyFrom (c, 0, c < ch ? in : other, c < ch ? c : c - ch, 0, n);
    feed (p, b, block);
    Buffer out (ch, n); for (int c = 0; c < ch; ++c) out.copyFrom (c, 0, b, c, late, n);
    return { out, late, p.live[0].change, p.live[0].level, p.live[0].threshold };
}

Buffer make (int n, std::function<float (int)> g) { Buffer b (2, n); for (int i = 0; i < n; ++i) { const float v = g (i); b.setSample (0, i, v); b.setSample (1, i, v); } return b; }
Buffer sine (double hz, float db, int n = 2 * sec, double fs = sec) { const float level = dbToGain (db); return make (n, [=] (int i) { return level * (float) std::sin (twoPi * hz * i / fs); }); }
Buffer plus (Buffer a, const Buffer& b) { for (int c = 0; c < 2; ++c) a.addFrom (c, 0, b, c, 0, a.getNumSamples()); return a; }

// A rough trap beat: kick, snare, hats, 808, a pad and a buzzy lead. Peaks at -1 dB.
Buffer beat (int n)
{
    juce::Random r (4); Buffer b (2, n); double p808 = 0, lead = 0; float hp = 0, last = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / (double) sec, step = std::fmod (t, 0.5), bar = std::fmod (t, 2.0); const int q = (int) (bar / 0.5);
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
        b.setSample (0, i, (float) (d + low + m + wide)); b.setSample (1, i, (float) (d + low + m - wide));
    }
    b.applyGain (dbToGain (-1) / b.getMagnitude (0, n)); return b;
}

double worst (const Buffer& a, const Buffer& b, int from = 4800) { double m = 0; for (int c = 0; c < a.getNumChannels(); ++c) for (int i = from; i < a.getNumSamples() - from; ++i) m = std::max (m, (double) std::abs (a.getSample (c, i) - b.getSample (c, i))); return 20 * std::log10 (m + 1e-12); }
double tone (const Buffer& b, double hz, int from, int n, int ch = 0, double fs = sec)
{
    double s = 0, c = 0; for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (twoPi * i / n), v = w * b.getSample (ch, from + i); s += v * std::sin (twoPi * hz * i / fs); c += v * std::cos (twoPi * hz * i / fs); }
    return 20 * std::log10 (4 * std::hypot (s, c) / n + 1e-12);
}
double change (const Buffer& a, const Buffer& b, double hz, int from = sec, int n = sec / 2, int ch = 0, double fs = sec) { return tone (b, hz, from, n, ch, fs) - tone (a, hz, from, n, ch, fs); }
double thd (const Buffer& b, double hz)
{
    const int n = 32768; juce::dsp::FFT fft (15); std::vector<float> d ((size_t) n * 2, 0.0f);
    for (int i = 0; i < n; ++i) { const double u = twoPi * i / n; d[(size_t) i] = b.getSample (0, sec + i) * (float) (0.35875 - 0.48829 * std::cos (u) + 0.14128 * std::cos (2 * u) - 0.01168 * std::cos (3 * u)); }
    fft.performFrequencyOnlyForwardTransform (d.data()); double t = 0, rest = 0;
    for (int i = 4; i < n / 2; ++i) (std::abs (i * (double) sec / n - hz) < 9 ? t : rest) += (double) d[(size_t) i] * d[(size_t) i];
    return 10 * std::log10 (rest / t + 1e-30);
}

void sound()
{
    const auto song = beat (6 * sec);
    std::cout << "Clean path\n";
    { const auto r = run ({}, song); check (worst (r.out, song) < -200, "no bands: every sample is untouched, delay " + juce::String (r.latency) + " samples"); }
    { auto quiet = song; quiet.applyGain (dbToGain (-60)); auto s = preset (startPreset); for (auto& b : s.bands) { b.autoThreshold = false; b.threshold = -30; } check (worst (run (s, quiet).out, quiet) < -200, "so is anything under the thresholds, with four bands on"); }
    { auto s = preset (6); s.mix = 0; check (worst (run (s, song).out, song) < -100, "Mix at 0 is the untouched song"); }
    { auto s = preset (6); const auto wet = run (s, song).out; s.difference = true; check (worst (plus (run (s, song).out, wet), song) < -90, "what it takes out plus what is left is the song"); }
    { auto s = preset (startPreset); s.output = -6; auto low = run (s, song).out; low.applyGain (dbToGain (6)); s.output = 0; check (worst (low, run (s, song).out) < -90, "output only changes the level"); }

    std::cout << "Dynamic\n";
    for (int kind : { bell, lowShelf, highShelf })
    {
        auto b = band (kind == bell ? 1000.0f : kind == lowShelf ? 150.0f : 5000.0f, kind, -8, -60); double off = 0; juce::String all;
        const auto loud = sine (b.freq, -3);
        for (double hz : { 60.0, 300.0, 1800.0, 9000.0 }) { const auto in = plus (loud, sine (hz, -50)); const auto r = run (one (b), in); const double got = change (in, r.out, hz), want = shapeDb (b, r.change, (float) hz); all << " " << f (got) << "/" << f (want); off = std::max (off, std::abs (got - want)); }
        check (off < 0.35, juce::String (kind == bell ? "bell" : kind == lowShelf ? "low shelf" : "high shelf") + ": the graph draws what it does (measured/drawn" + all + ")");
    }
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        double off = 0; juce::String where;
        for (auto [kind, hz, gain] : { std::tuple { bell, 9000.0f, -12.0f }, { bell, 15000.0f, 8.0f }, { bell, 6000.0f, -4.0f }, { highShelf, 9000.0f, -12.0f }, { highShelf, 6000.0f, 8.0f }, { lowShelf, 60.0f, -12.0f }, { bell, 30.0f, 12.0f } })
        {
            auto b = band (hz, kind, 0, 0); b.gain = gain; Engine e; e.set (one (b)); e.prepare (fs);
            const int n = 1 << 16; std::vector<float> l ((size_t) n * 2, 0.0f), r; l[0] = 1; r = l;      // a single click, and then what comes out by frequency
            for (int i = 0; i < n; i += 256) e.process (l.data() + i, r.data() + i, 256);
            juce::dsp::FFT fft (16); fft.performFrequencyOnlyForwardTransform (l.data());
            for (int i = 24; i * fs / n < 20000; ++i) { const float at = (float) (i * fs / n); const double d = std::abs (gainToDb (l[(size_t) i]) - shapeDb (b, gain, at)); if (d > off) { off = d; where = f (hz, 0) + " Hz band, at " + f (at, 0); } }
        }
        check (off < 0.4, "all the way up to 20 kHz the graph draws what it does, at " + f (fs / 1000) + " kHz: " + f (off, 2) + " dB off at most (" + where + ")");
    }
    {
        auto b = band (1000, bell, -4, -30); juce::String all; double last = 1; bool falls = true, held = true;
        for (float db : { -45.0f, -33.0f, -27.0f, -20.0f, -10.0f, -1.0f }) { const auto in = sine (1000, db); const double d = change (in, run (one (b), in).out, 1000); all << " " << f (d); falls = falls && d <= last + 0.01; last = d; held = held && d > -4.05 && (db > -40 || std::abs (d) < 0.001); }
        check (falls && held && last < -3.5, "threshold -30, range -4, tones from -45 to -1 dB:" + all);
    }
    for (double hz : { 35.0, 60.0, 150.0, 997.0, 5003.0 })
    {
        juce::String all; double most = -200;
        for (bool quick : { false, true }) { auto b = band ((float) hz, hz < 70 ? lowShelf : bell, -8, -22); if (quick) { b.autoAttack = b.autoRelease = false; b.attack = 1; b.release = 30; } const double t = thd (run (one (b), sine (hz, -8, 2 * sec)).out, hz); most = std::max (most, t); all << " " << f (t); }
        check (most < -70, "no distortion on a held " + f (hz, 0) + " Hz (automatic, and very fast by hand):" + all + " dB");
    }
    {
        auto when = [] (float hz, bool back) { auto in = make (3 * sec, [=] (int i) { return (i > sec && i < 2 * sec ? 0.5f : 0.05f) * (float) std::sin (twoPi * hz * i / sec); }); auto b = band (hz, bell, -6, -20); const auto out = run (one (b), in).out;
            const int from = back ? 2 * sec : sec; auto gain = [&] (int i) { const int n = std::max (96, (int) (sec / hz)); return gainToDb (out.getRMSLevel (0, i, n) / in.getRMSLevel (0, i, n)); }; const float full = gain (2 * sec - 4800); int i = from + 480 * (back ? 1 : 0);
            while (i < from + sec / 2 && (back ? gain (i) < full * 0.37f : gain (i) > full * 0.63f)) i += 24; return (i - from) * 1000.0 / sec; };
        const double a[] { when (60, false), when (300, false), when (1500, false), when (8000, false) }, r[] { when (60, true), when (300, true), when (1500, true), when (8000, true) };
        check (a[0] > a[1] && a[1] > a[2] && a[2] >= a[3] && r[0] > r[1] && r[1] > r[2] && r[2] > r[3], "automatic is slower for lows: at 60, 300, 1500, 8000 Hz it goes down in " + f (a[0], 0) + ", " + f (a[1], 0) + ", " + f (a[2], 0) + ", " + f (a[3], 0) + " ms and comes back in " + f (r[0], 0) + ", " + f (r[1], 0) + ", " + f (r[2], 0) + ", " + f (r[3], 0));
    }
    { const auto bass = sine (45, -6); check (std::abs (run (one (band (300, bell, -8, -26)), bass).change) < 0.5f, "a loud 45 Hz bass doesn't set off a band at 300 Hz"); }
    {
        auto b = band (3000, bell, -4, 0); b.gain = 5; const auto quiet = sine (3000, -30), loud = sine (3000, -3); auto held = b; held.threshold = -24;
        const double up = change (quiet, run (one (b), quiet).out, 3000), soft = change (quiet, run (one (held), quiet).out, 3000), hard = change (loud, run (one (held), loud).out, 3000);
        check (std::abs (up - 5) < 0.02 && std::abs (soft - 5) < 0.02 && hard > 0.95 && hard < 1.7, "a gain of 5 is always there (" + f (up, 2) + "), and a loud sound brings it down to " + f (hard, 2));
        b.mode = spectral; const double both = change (quiet, run (one (b), quiet).out, 3000); check (std::abs (both - 5) < 0.02, "also on a spectral band (" + f (both, 2) + ")");
    }

    std::cout << "Spectral\n";
    {
        juce::Random r (3); auto noise = make (3 * sec, [&] (int) { return 0.1f * (r.nextFloat() * 2 - 1); }); const auto in = plus (noise, sine (3100, -16, 3 * sec));
        auto b = band (3000, bell, -10, -34, spectral); juce::String all; double near[3]; int i = 0;
        for (float sharp : { 0.0f, 0.5f, 1.0f })
        {
            b.sharp = sharp; CleanerProcessor p; apply (p, one (b)); p.setPlayConfigDetails (2, 2, sec, 512); p.prepareToPlay (sec, 512); auto copy = in; feed (p, copy, 512);
            auto at = [&] (float hz) { return p.cut[(size_t) juce::roundToInt (Spectral::perOctave * std::log2 (hz / 20))].load(); };
            near[i++] = at (2350); all << "  " << f (sharp * 100, 0) << "%: tone " << f (at (3100)) << ", near it " << f (at (2350));
            if (sharp == 0.5f) { const double d = change (in, copy, 3100, 2 * sec); check (d < -5 && std::abs (at (1200)) < 1.0f, "a tone that sticks out of noise is cut " + f (d) + " dB, the noise an octave away stays"); }
        }
        check (near[0] < near[2] - 1, "Sharpness narrows the cut." + all);
    }
    {
        auto b = band (3000, bell, -14, -55, spectral); b.autoAttack = false; b.attack = 0.5f;
        const auto in = make (2 * sec, [] (int i) { return i < sec ? 0.0f : 0.5f * (float) (std::sin (twoPi * 3000 * (i - sec) / sec) * std::exp (-(i - sec) / 1500.0)); }); const auto out = run (one (b), in).out;
        check (out.getMagnitude (0, sec) < 1e-7f, "nothing is heard before a hit out of silence (" + f (gainToDb (out.getMagnitude (0, sec)), 0) + " dB)");
    }
    for (double hz : { 60.0, 300.0, 1000.0, 4000.0 }) { auto b = band ((float) hz, bell, -8, -40, spectral); const auto in = sine (hz, -10); const auto out = run (one (b), in).out; const double t = thd (out, hz), d = change (in, out, hz); check (t < -70 && d < -4, "a held " + f (hz, 0) + " Hz goes down " + f (-d) + " dB with no distortion (" + f (t) + ")"); }

    for (float hz : { 50.0f, 90.0f, 150.0f })
    {
        juce::Random r (5); const auto in = plus (sine (hz, -10), make (4 * sec, [&] (int) { return (r.nextFloat() * 2 - 1) * 0.1f; })); auto s = band (hz, bell, -8, -40, spectral); s.width = 3; auto d = s; d.mode = dynamic; const auto a = run (one (s), in).out, b = run (one (d), in).out;
        const double hit = change (in, a, hz), below = change (in, a, hz * 0.6), all = change (in, b, hz * 0.6);
        check (hit < -5 && below > -1.5 && all < -4, "in the lows it only takes the note that sticks out of a noise: at " + f (hz, 0) + " Hz " + f (hit) + " dB, and the noise below it " + f (below) + " (Dynamic takes " + f (all) + " there)");
    }

    std::cout << "Mid and side\n";
    {
        Buffer both (2, 2 * sec); for (int i = 0; i < both.getNumSamples(); ++i) { const float m = 0.3f * (float) std::sin (twoPi * 1000 * i / sec), s = 0.3f * (float) std::sin (twoPi * 1300 * i / sec); both.setSample (0, i, m + s); both.setSample (1, i, m - s); }
        auto part = [] (const Buffer& b, int which) { Buffer o (2, b.getNumSamples()); for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) o.setSample (c, i, 0.5f * (b.getSample (0, i) + (which == 0 ? 1 : -1) * b.getSample (1, i))); return o; };
        for (int m : { (int) dynamic, (int) spectral }) for (int ch : { (int) mid, (int) side })
        {
            auto b = band (1100, bell, -8, -40, m); b.channel = ch; const auto out = run (one (b), both).out; const int in = ch == mid ? 0 : 1; const double hz[] { 1000, 1300 };
            const double hit = change (part (both, in), part (out, in), hz[in]), spared = worst (part (both, 1 - in), part (out, 1 - in));
            check (hit < -3 && spared < -100, juce::String (m == dynamic ? "Dynamic" : "Spectral") + " on " + (ch == mid ? "Mid" : "Side") + " turns that down " + f (-hit) + " dB and leaves the other alone");
        }
        for (int ch : { (int) stereo, (int) mid, (int) side })
        {
            CleanerProcessor p; auto b = band (1100, bell, 0, 0); b.on = false; b.channel = ch; b.width = 1; apply (p, one (b)); p.setPlayConfigDetails (2, 2, sec, 480); p.prepareToPlay (sec, 480); p.solo = 0;
            auto in = plus (plus (both, sine (100, -12, 2 * sec)), sine (9000, -12, 2 * sec)); auto out = in; feed (p, out, 480);
            const double m = tone (part (out, 0), 1000, sec, sec / 2) - tone (part (in, 0), 1000, sec, sec / 2), s = tone (part (out, 1), 1300, sec, sec / 2) - tone (part (in, 1), 1300, sec, sec / 2), low = change (in, out, 100), high = change (in, out, 9000);
            check ((ch == side ? m < -60 : m > -2) && (ch == mid ? s < -60 : s > -3) && low < -30 && high < -30, juce::String (ch == stereo ? "Solo" : ch == mid ? "Solo on Mid" : "Solo on Side") + ": mid " + f (m) + ", side " + f (s) + ", and far away " + f (low) + " and " + f (high) + " dB");
        }
        auto left = both; left.applyGain (1, 0, left.getNumSamples(), 0.1f); const auto out = run (one (band (1100, bell, -8, -40)), left).out; check (std::abs (change (left, out, 1000, sec, sec / 2, 0) - change (left, out, 1000, sec, sec / 2, 1)) < 0.05, "left and right always move together");
    }

    std::cout << "Sidechain\n";
    {
        const auto bass = sine (60, -10, 3 * sec), silence = make (3 * sec, [] (int) { return 0.0f; });
        const auto kick = make (3 * sec, [] (int i) { const double t = std::fmod (i / (double) sec, 0.5); return (float) (0.9 * std::sin (twoPi * (50 * t + 2 * (1 - std::exp (-t * 40)))) * std::exp (-t * 14)); });
        auto b = band (60, bell, -9, -26); b.autoAttack = b.autoRelease = true; b.sidechain = true;
        check (worst (run (one (b), bass, silence).out, bass) < -200, "a band on the sidechain leaves this track alone while the other one is silent, however loud this one is");
        check (worst (run (one (b), silence, kick).out, silence) < -200, "the other track is never heard");
        auto look = [&] (const BandSettings& s, const Buffer& other) { const auto out = run (one (s), bass, other).out; auto at = [&] (double ms) { const int i = 2 * sec + (int) (ms * 48), n = 800; return (double) gainToDb (out.getRMSLevel (0, i, n) / bass.getRMSLevel (0, i, n)); }; return std::pair (at (30), at (470)); };
        const auto [hit, after] = look (b, kick); check (hit < -5.5 && after > -1.5, "a kick there dips the bass " + f (-hit) + " dB, and it is back before the next one (" + f (after) + ")");
        b.autoThreshold = true; const auto [byItself, later] = look (b, kick); check (byItself < -4 && later > -2, "also with an automatic threshold (" + f (byItself) + ", " + f (later) + ")");
        Buffer mono (1, 3 * sec); mono.copyFrom (0, 0, kick, 0, 0, 3 * sec); const auto [one1, two2] = look (b, mono); check (std::abs (one1 - byItself) < 0.1 && std::abs (two2 - later) < 0.1, "a mono track on the sidechain works the same");
        for (int ch : { (int) mid, (int) side }) { auto c = b; c.channel = ch; const auto wide = make (3 * sec, [] (int i) { return 0.3f * (float) std::sin (twoPi * 60 * i / sec); }); auto in = wide; if (ch == side) in.applyGain (1, 0, in.getNumSamples(), -1); const auto out = run (one (c), in, kick).out; const double d = gainToDb (out.getRMSLevel (0, 2 * sec + 1440, 800) / in.getRMSLevel (0, 2 * sec + 1440, 800)); check (d < -4, juce::String (ch == mid ? "Mid" : "Side") + " dips to a kick in the middle too (" + f (d) + ")"); }
        Buffer thin (1, 3 * sec); thin.copyFrom (0, 0, bass, 0, 0, 3 * sec); check (gainToDb (run (one (b), thin, kick).out.getRMSLevel (0, 2 * sec + 1440, 800) / thin.getRMSLevel (0, 2 * sec + 1440, 800)) < -4, "on a mono track with a stereo sidechain as well");
        const auto here = plus (sine (2000, -20, 3 * sec), sine (3000, -20, 3 * sec)), voice = sine (3000, -10, 3 * sec); auto s = band (2500, bell, -9, -40, spectral); s.sidechain = true;
        const auto out = run (one (s), here, voice).out; const double same = change (here, out, 3000), next = change (here, out, 2000); check (same < -4 && next > -1, "a spectral band makes room only where the other track sticks out (3000 Hz " + f (same) + ", 2000 Hz " + f (next) + ")");
        { auto both = one (band (60, bell, -9, -26)); both.bands[1] = b; both.bands[1].freq = 3000; check (std::abs (run (both, bass, kick).change - run (both, bass, silence).change) < 0.01f, "bands that listen to this track don't notice the other one"); }
    }
}

void listening()
{
    std::cout << "Listening\n";
    const auto song = beat (16 * sec);
    {
        CleanerProcessor p; p.setPlayConfigDetails (2, 2, sec, 480); p.prepareToPlay (sec, 480); auto b = song; float least = 0, first = 0, last = 0;
        feed (p, b, 480, [&] (CleanerProcessor& q, int at) { if (at == 480) first = q.live[1].threshold; last = q.live[1].threshold; least = std::min (least, q.live[1].change.load()); });
        check (! p.listens && ! p.listening && first == last && least < -1, "opens with listening off: thresholds stay at their starting points (" + f (first) + " dB), and the bands already dip (" + f (least) + ")");
        p.listen(); b = song; feed (p, b, 480); const float fits = p.live[1].threshold; p.listens = false; Buffer none (2, sec); none.clear(); feed (p, none, 480); const float off = p.live[1].threshold; p.listen(); none.clear(); feed (p, none, 480);
        check (std::abs (fits - first) > 0.5f && std::abs (off - first) < 0.05f && p.listening, "on, it fits them to the song (" + f (fits) + "). Off goes back to the starting points, and on listens afresh");
        juce::MemoryBlock data, old; p.getStateInformation (data); auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), (int) data.getSize()); CleanerProcessor q; q.setStateInformation (data.getData(), (int) data.getSize());
        xml->removeAttribute ("listens"); juce::AudioProcessor::copyXmlToBinary (*xml, old); CleanerProcessor r; r.setStateInformation (old.getData(), (int) old.getSize()); check (q.listens && r.listens, "saved with the song, and a song from version 1.0 that has listened stays the way it was");
    }
    auto start = [] (CleanerProcessor& p) { p.setPlayConfigDetails (2, 2, sec, 480); p.prepareToPlay (sec, 480); if (! p.listens) p.listen(); };
    CleanerProcessor p; start (p); std::vector<float> seen;
    { auto b = song; feed (p, b, 480, [&] (CleanerProcessor& q, int at) { if (at % sec == 0) seen.push_back (q.live[0].threshold); }); }
    check (! p.listening && std::abs (seen[8] - seen[15]) < 0.02f, "a new one listens for 6 seconds, then holds its thresholds (" + f (seen[1]) + " to " + f (seen[15]) + " dB)");
    const float before = p.live[1].threshold;
    { auto b = song; b.applyGain (dbToGain (-12)); feed (p, b, 480); check (std::abs (p.live[1].threshold - before) < 0.02f, "a quiet part changes nothing"); p.listen(); b = song; b.applyGain (dbToGain (-12)); feed (p, b, 480); check (std::abs (p.live[1].threshold - before + 12) < 0.7f, "the button makes it listen again (12 dB quieter: " + f (p.live[1].threshold - before) + ")"); }
    { auto b = song; feed (p, b, 480); check (std::abs (p.live[1].threshold - before) < 0.7f, "a much louder part makes it listen by itself"); }
    { Buffer b (2, 4 * sec); b.clear(); p.listen(); feed (p, b, 480); check (p.listening && p.progress < 0.01f && std::abs (p.live[1].threshold - before) < 0.7f, "silence doesn't count"); }
    {
        CleanerProcessor q; start (q); auto b = song; feed (q, b, 480); juce::MemoryBlock data; q.getStateInformation (data);
        CleanerProcessor r; r.setStateInformation (data.getData(), (int) data.getSize()); start (r); Buffer silent (2, sec); silent.clear(); feed (r, silent, 480); bool same = ! r.listening;
        for (int i = 0; i < 4; ++i) same = same && std::abs (r.live[(size_t) i].threshold - q.live[(size_t) i].threshold) < 0.1f; check (same, "a saved song opens with the same thresholds, without listening again");
        {
            CleanerProcessor a; a.put (0, ParamIDs::sidechain, 1); a.listen(); a.enableAllBuses(); a.setRateAndBufferSizeDetails (sec, 480); a.prepareToPlay (sec, 480); Buffer four (4, 10 * sec); four.clear(); for (int c = 0; c < 4; ++c) four.copyFrom (c, 0, song, c % 2, 0, 10 * sec); four.applyGain (2, 0, 10 * sec, 0.25f); four.applyGain (3, 0, 10 * sec, 0.25f); feed (a, four, 480);
            juce::MemoryBlock saved; a.getStateInformation (saved); CleanerProcessor z; z.setStateInformation (saved.getData(), (int) saved.getSize()); z.enableAllBuses(); z.setRateAndBufferSizeDetails (sec, 480); z.prepareToPlay (sec, 480); Buffer none (4, sec); none.clear(); feed (z, none, 480);
            check (a.hearsSide && ! z.hearsSide && z.band (0).sidechain && std::abs (a.live[0].threshold - z.live[0].threshold) < 0.1f && a.live[0].threshold < q.live[0].threshold - 8, "so does a band on the sidechain, with the threshold for that track");
        }
        r.put (0, ParamIDs::freq, 200); silent.clear(); feed (r, silent, 480); check (std::abs (r.live[0].threshold - q.live[0].threshold) > 0.3f, "an automatic threshold follows a band that is moved");
        r.put (0, ParamIDs::threshold, -33); r.put (0, ParamIDs::autoThreshold, 0); silent.clear(); feed (r, silent, 480); r.listen(); b = song; feed (r, b, 480); check (std::abs (r.live[0].threshold + 33) < 0.01f, "one set by hand stays put");
    }
    std::cout << "Presets on the beat (typical and strongest dip, dB)\n";
    for (int i = 0; i < presetCount; ++i)
    {
        CleanerProcessor q; q.usePreset (i); start (q); auto b = song; std::vector<float> d[bandCount];
        feed (q, b, 480, [&] (CleanerProcessor& c, int at) { if (at > 8 * sec) for (int k = 0; k < bandCount; ++k) d[k].push_back (c.live[(size_t) k].change); });
        juce::String all; bool fits = true, finite = true; for (int k = 0; k < bandCount; ++k) { const auto& s = presets[i].bands[k]; if (! s.used) continue; std::sort (d[k].begin(), d[k].end()); all << "  " << f (d[k][d[k].size() / 2]) << "/" << f (d[k][0]); fits = fits && d[k][0] >= s.range - 0.01f; }
        for (int n = 0; n < b.getNumSamples(); ++n) finite = finite && std::abs (b.getSample (0, n)) < 2; check (fits && finite, juce::String (presets[i].name) + ":" + all);
    }
}

void hosts()
{
    std::cout << "In a host\n";
    const auto song = beat (3 * sec); const auto rescue = preset (6);
    { const auto a = run (rescue, song, sec, 512).out; check (worst (run (rescue, song, sec, 37).out, a) < -80 && worst (run (rescue, song, sec, 2048).out, a) < -80, "sounds the same at any buffer size"); }
    for (double fs : { 44100.0, 88200.0, 96000.0, 192000.0 })
    {
        juce::String all; bool fine = true; const int n = (int) fs * 2;
        for (int m : { (int) dynamic, (int) spectral }) { const auto in = sine (3000, -8, n, fs); const auto r = run (one (band (3000, bell, -8, -36, m)), in, fs); const double d = change (in, r.out, 3000, (int) fs, (int) fs / 2, 0, fs); fine = fine && d < -4 && d > -8.1; all << "  " << f (d) << " dB"; if (m == spectral) all << ", delay " << f (r.latency * 1000 / fs) << " ms"; }
        check (fine, f (fs / 1000) + " kHz:" + all);
    }
    { Buffer mono (1, 2 * sec); mono.copyFrom (0, 0, sine (1000, -6), 0, 0, 2 * sec); const auto out = run (one (band (1000, bell, -6, -30)), mono).out; check (change (mono, out, 1000) < -4, "works on a mono track"); }
    {   // Turning, switching and moving while a tone plays: nothing may jump.
        const auto in = sine (400, -12, 4 * sec); auto jump = [] (const Buffer& b) { double m = 0; for (int i = 4800; i < b.getNumSamples() - 4800; ++i) m = std::max (m, (double) std::abs (b.getSample (0, i + 1) - 2 * b.getSample (0, i) + b.getSample (0, i - 1))); return m; };
        auto s = one (band (400, bell, -8, -30)); s.bands[1] = band (450, bell, -6, -30, spectral); s.bands[1].gain = 2;
        const auto out = run (s, in, sec, 480, [] (CleanerProcessor& p, int at)
        {
            using namespace ParamIDs; const int k = at / 4800; if (at % 4800 != 0) return;
            switch (k % 12) { case 1: p.put (0, on, 0); break; case 2: p.put (0, on, 1); break; case 3: p.put (0, mode, spectral); break; case 4: p.put (0, mode, dynamic); break; case 5: p.put (0, channel, mid); break; case 6: p.put (0, channel, stereo); break;
                              case 7: p.put (0, freq, 900); break; case 8: p.put (0, freq, 400); break; case 9: p.put (0, kind, lowShelf); break; case 10: p.put (0, kind, bell); break; case 11: p.put (1, used, (float) (k / 12 % 2)); break; default: p.put (0, range, k % 24 == 0 ? -12.0f : 6.0f); }
        }).out;
        const auto alone = run (s, in, sec, 480, [] (CleanerProcessor& p, int at) { const int k = at / 4800; if (at % 4800 == 0) p.solo = k % 3 == 2 ? -1 : k % 3; }).out;
        check (jump (alone) < jump (in) * 2.5, "nor from solo (" + f (jump (alone) / jump (in), 2) + ")");
        check (jump (out) < jump (in) * 2.5, "no clicks from switching and moving bands while it plays (" + f (jump (out) / jump (in), 2) + " times the tone's own bend)");
    }
    {
        CleanerProcessor p; p.setPlayConfigDetails (2, 2, sec, 480); p.prepareToPlay (sec, 480); p.setNonRealtime (true); p.solo = 1; auto b = song; feed (p, b, 480);
        CleanerProcessor q; q.setPlayConfigDetails (2, 2, sec, 480); q.prepareToPlay (sec, 480); auto c = song; feed (q, c, 480); check (worst (b, c) < -200, "a forgotten solo never gets into a bounce");
        juce::MemoryBlock data; p.getStateInformation (data); CleanerProcessor r; r.setStateInformation (data.getData(), (int) data.getSize()); check (r.solo == -1, "or into the song file");
        auto& ids = p.getParameters(); check (ids.size() == 4 + 17 * bandCount && ids[4 + 16 * bandCount]->getName (40) == "Band 1 Sidechain" && ids[3 + 16 * bandCount]->getName (40) == "Hear What It Takes Out", "the new controls come after all the old ones, so automation from 1.0 stays right");
    }
    {
        CleanerProcessor p; const auto s = rescue; apply (p, s); p.usePreset (0); p.put (1, ParamIDs::gain, 3); p.put (1, ParamIDs::range, -9); p.put (2, ParamIDs::sidechain, 1); p.zoom = 2; check (p.presetChanged(), "a changed preset is marked");
        juce::MemoryBlock data; p.getStateInformation (data); CleanerProcessor q; q.setStateInformation (data.getData(), (int) data.getSize()); bool same = q.preset == p.preset;
        for (auto* a : p.getParameters()) same = same && std::abs (a->getValue() - q.getParameters()[a->getParameterIndex()]->getValue()) < 1e-4f; check (same && q.zoom == 2, "everything is saved with the song");
    }
    {
        juce::Random r (9); Buffer wild (2, 2 * sec); for (int c = 0; c < 2; ++c) for (int i = 0; i < wild.getNumSamples(); ++i) wild.setSample (c, i, (r.nextFloat() * 2 - 1) * ((i / 6000) % 3 == 0 ? 8.0f : 0.001f));
        auto s = rescue; for (auto& b : s.bands) { b.range = lowest; b.autoThreshold = false; b.threshold = -60; b.sharp = 1; } const auto out = run (s, wild).out; bool fine = true; for (int i = 0; i < out.getNumSamples(); ++i) fine = fine && std::isfinite (out.getSample (0, i)) && std::abs (out.getSample (0, i)) < 20; check (fine, "far too loud noise with everything at the end stays stable");
    }
    for (int i : { startPreset, 6 }) { CleanerProcessor p; p.usePreset (i); p.setPlayConfigDetails (2, 2, sec, 256); p.prepareToPlay (sec, 256); auto b = beat (8 * sec); const auto t = juce::Time::getMillisecondCounterHiRes(); feed (p, b, 256); const double load = (juce::Time::getMillisecondCounterHiRes() - t) / 80; check (load < 25, juce::String (presets[i].name) + " takes " + f (load) + "% of one processor core"); }
}

void hands()
{
    std::cout << "By hand\n";
    CleanerProcessor p; p.setPlayConfigDetails (2, 2, sec, 480); p.prepareToPlay (sec, 480);
    std::unique_ptr<juce::AudioProcessorEditor> made (p.createEditor()); auto& e = *dynamic_cast<CleanerEditor*> (made.get()); e.setSize (CleanerEditor::designWidth, CleanerEditor::designHeight); e.step (0);
    auto mouse = juce::Desktop::getInstance().getMainMouseSource(); const auto now = juce::Time::getCurrentTime();
    using M = juce::ModifierKeys;
    auto event = [&] (juce::Component& c, Point at, Point from, int mods, int clicks) { return juce::MouseEvent (mouse, at, mods, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, now, from, now, clicks, at.getDistanceFrom (from) > 3); };
    auto drag = [&] (juce::Component& c, Point from, Point by, int mods = M::leftButtonModifier) { c.mouseDown (event (c, from, from, mods, 1)); if (by != Point()) for (int i = 1; i <= 4; ++i) c.mouseDrag (event (c, from + by * ((float) i / 4), from, mods, 1)); c.mouseUp (event (c, from + by, from, mods, 1)); e.step (0); };
    auto at = [&] (int band) { return e.graph.place ({ band }); };

    check (! e.panel.isVisible() && ! e.graph.count(), "opens with nothing selected");
    { check (! e.listens.getToggleState() && e.again.getButtonText() == "Listen", "opens with listening off"); e.listens.onClick(); e.step (0); check (p.listens && e.listens.getToggleState() && e.again.getButtonText() == "Listen again", "its button turns it on"); e.listens.onClick(); e.step (0); check (! p.listens, "and off"); e.again.onClick(); check (p.listens, "clicking Listen turns it on too"); p.listens = false; e.step (0); }
    drag (e.graph, at (2), {}); check (e.panel.isVisible() && e.panel.band == 2, "a click on a dot opens its panel");
    { const auto was = p.band (2); drag (e.graph, at (2), { 60, 34 }); const auto b = p.band (2); check (std::abs (b.range - was.range + 2) < 0.05f && std::abs (Graph::x (b.freq) - Graph::x (was.freq) - 60) < 0.5f, "dragging the dot moves the frequency and how far it dips (" + f (b.freq, 0) + " Hz, " + f (b.range) + " dB)"); }
    { const auto was = at (0); drag (e.graph, was, { 0, 20 }); check (std::abs (at (0).y - was.y - 20) < 0.5f, "a shelf's dot stays under the mouse too"); }
    {
        const auto usual = Graph::scale (Graph::usual), wide = Graph::scale (0); auto is = [&] (Graph::Scale s, float db) { return std::abs (at (1).y - s.y (db)) < 0.1f && at (1).y > 12 && at (1).y < Graph::height - Graph::wordsHeight; };
        check (std::abs (usual.y (16) - 18) < 0.1f && std::abs (usual.y (-20) - 630) < 0.1f && is (usual, -4), "opens on +16 to -20"); p.put (1, ParamIDs::range, lowest); e.step (0); const bool low = is (usual, lowest); p.put (1, ParamIDs::range, highest); e.step (0);
        check (low && is (usual, highest), "a band fits on it as far as it can go"); p.put (1, ParamIDs::gain, highest); e.step (0); check (is (wide, 2 * highest), "with Gain up there too, the graph zooms out");
        p.put (1, ParamIDs::gain, 0); p.put (1, ParamIDs::range, -4); e.step (0); check (is (usual, -4), "and comes back in"); p.put (1, ParamIDs::gain, 6); e.step (0);
        // Up past the top in one go, the graph zooming out on the way.
        const auto from = at (1); e.graph.mouseDown (event (e.graph, from, from, M::leftButtonModifier, 1)); bool seen = true;
        for (int i = 1; i <= 30; ++i) { e.graph.mouseDrag (event (e.graph, from - Point (0, 15.0f * (float) i), from, M::leftButtonModifier, 1)); e.step (0.03); seen = seen && at (1).y > 11.9f; }
        const float high = p.band (1).range; e.graph.mouseUp (event (e.graph, from, from, M::leftButtonModifier, 1)); check (seen && high > 11.99f, "a dot can be dragged past the top (" + f (high) + " dB)"); p.put (1, ParamIDs::gain, 0); p.put (1, ParamIDs::range, -4); e.step (0);
    }
    drag (e.graph, { 60, 40 }, {}); check (! e.panel.isVisible() && ! e.graph.count(), "a click on empty graph lets go");
    {
        const float a = p.band (1).range, b = p.band (2).range, c = p.band (0).range; const float x = at (1).x - 30, y = std::max (at (1).y, at (2).y) + 30;
        drag (e.graph, { x, 200 }, { at (2).x + 30 - x, y - 200 }); check (e.graph.count() == 2 && e.graph.has (1) && e.graph.has (2) && ! e.panel.isVisible(), "a box selects the bands inside it");
        drag (e.graph, at (1), { 25, -17 }); check (std::abs (p.band (1).range - a - 1) < 0.05f && std::abs (p.band (2).range - b - 1) < 0.05f && p.band (0).range == c && std::abs (p.band (1).freq - 255) < 1, "and they go up together, by the same amount");
        drag (e.graph, at (1), { 0, 600 }); check (std::abs ((p.band (1).range - p.band (2).range) - (a - b)) < 0.05f, "and keep their distance at the end of the scale");
    }
    p.usePreset (startPreset); e.step (0);
    {
        auto press = [&] { e.zoom.onClick(); e.step (0); return e.zoom.getButtonText(); };
        check (e.zoom.getButtonText().startsWith ("+16 ") && press().startsWith ("+8 ") && std::abs (at (1).y - Graph::scale (2).y (-4)) < 0.1f, "the zoom button goes from +16 to +8");
        p.put (1, ParamIDs::range, -10); e.step (0); drag (e.graph, at (1), {}); check (e.panel.isVisible() && ! e.panel.getBounds().contains ((at (1) + e.graph.getPosition().toFloat()).toInt()) && ! e.panel.getBounds().intersects (e.zoom.getBounds()), "the panel moves up when it would cover the dot");
        p.put (1, ParamIDs::range, -18); e.step (0); check (e.zoom.getButtonText().startsWith ("+16 "), "a band that needs more room zooms it out"); p.put (1, ParamIDs::range, -4); e.step (0); check (e.zoom.getButtonText().startsWith ("+8 "), "and it comes back when there is room");
        check (press().startsWith ("+16 ") && e.panel.getY() == 550, "a second press shows everything again, with the panel at the bottom"); e.graph.select (0); e.step (0);
    }
    check (! p.presetChanged() && p.band (1).range == -4.0f, "a preset puts everything back");
    { const Point where (Graph::x (700), Graph::scale (1).zero); e.graph.mouseDoubleClick (event (e.graph, where, where, M::leftButtonModifier, 2)); e.step (0); const auto b = p.band (4); check (b.used && std::abs (b.freq - 700) < 5 && b.range == -4.0f && b.mode == dynamic && e.panel.band == 4, "a double-click on the line adds a band there"); }
    { for (float hz : { 40.0f, 14000.0f }) { const Point w (Graph::x (hz), Graph::scale (1).zero); e.graph.mouseDoubleClick (event (e.graph, w, w, M::leftButtonModifier, 2)); e.step (0); } int n = 0; for (int i = 0; i < bandCount; ++i) n += p.band (i).used; check (n == 6 && p.band (5).kind == lowShelf, "six at most"); }
    {
        const auto spot = at (4); e.graph.mouseDown (event (e.graph, spot, spot, M::rightButtonModifier, 1)); e.step (0); check (e.list.isVisible() && e.list.rows.size() == 17 && e.list.rows[0].ticked, "a right-click opens the list");
        auto pick = [&] (int row) { const auto c = e.list.rowPlace (row).getCentre(); e.list.mouseUp (event (e.list, c, c, M::leftButtonModifier, 1)); e.step (0); };
        pick (1); check (p.band (4).mode == spectral && ! e.list.isVisible(), "which changes it to Spectral");
        e.graph.mouseDown (event (e.graph, spot, spot, M::rightButtonModifier, 1)); pick (5); check (p.band (4).channel == side, "to Side"); e.graph.mouseDown (event (e.graph, spot, spot, M::rightButtonModifier, 1)); pick (12); check (p.band (4).sidechain, "to the sidechain"); e.graph.mouseDown (event (e.graph, spot, spot, M::rightButtonModifier, 1)); pick (14); check (p.solo == 4, "to solo"); e.graph.mouseDown (event (e.graph, spot, spot, M::rightButtonModifier, 1)); pick (14); check (p.solo == -1, "and back"); e.graph.mouseDown (event (e.graph, spot, spot, M::rightButtonModifier, 1)); pick (15); check (! p.band (4).on, "turns it off");
        e.graph.mouseDown (event (e.graph, spot, spot, M::rightButtonModifier, 1)); pick (16); check (! p.band (4).used && ! e.panel.isVisible(), "and removes it");
    }
    p.usePreset (startPreset); e.step (0); drag (e.graph, at (3), {});
    {
        auto& k = e.panel; check (p.band (3).autoAttack && std::abs (k.attack.getValue() - p.param (3, ParamIDs::attack).convertTo0to1 (usualAttack (6000))) < 0.01, "Attack starts on automatic, where the band sits");
        const double high = k.attack.getValue(); p.put (3, ParamIDs::freq, 100); e.step (0); check (k.attack.getValue() > high + 0.2, "and moves to slower when the band goes down"); p.put (3, ParamIDs::freq, 6000); e.step (0);
        k.attack.setValue (0.8, juce::sendNotificationSync); e.step (0); check (! p.band (3).autoAttack && std::abs (k.attack.getValue() - 0.8) < 0.01, "moving it by hand turns automatic off");
        k.attack.onReset(); e.step (0); check (p.band (3).autoAttack, "a double-click turns it on again");
        k.autoRelease.onClick(); e.step (0); check (! p.band (3).autoRelease && std::abs (p.band (3).release / usualRelease (6000) - 1) < 0.03f, "off automatic with the button, it stays where it was");
        k.gain.setValue (p.param (3, ParamIDs::gain).convertTo0to1 (6), juce::sendNotificationSync); e.step (0); check (std::abs (p.band (3).gain - 6) < 0.05f && p.band (3).range == -4.0f, "Gain is separate from Range");
        const auto ring = e.graph.place ({ 3, true }); drag (e.graph, ring, { 0, 17 }); check (std::abs (p.band (3).gain - 4) < 0.1f, "and can be dragged on the graph by its ring");
        k.power.onClick(); e.step (0); check (! p.band (3).on, "the power button turns the band off"); k.power.onClick(); e.step (0);
        k.follows.onPick (1); e.step (0); check (p.band (3).sidechain && k.follows.picked == 1 && std::abs (k.attack.getValue() - p.param (3, ParamIDs::attack).convertTo0to1 (usualAttack (p.band (3)))) < 0.01, "Sidechain in the panel, with a quicker automatic attack"); k.follows.onPick (0);
        k.solo.onClick(); e.step (0); check (p.solo == 3 && k.solo.getToggleState(), "S hears the band alone"); drag (e.graph, at (2), {}); check (p.solo == 2 && k.band == 2, "and goes along to the next band that is clicked");
        drag (e.graph, { 60, 40 }, {}); check (p.solo == -1, "a click beside the bands ends it"); drag (e.graph, at (3), {}); k.solo.onClick(); k.solo.onClick(); e.step (0); check (p.solo == -1 && ! k.solo.getToggleState(), "so does S again"); k.solo.onClick(); p.usePreset (0); e.step (0); check (p.solo == -1, "or a preset without that band"); p.usePreset (startPreset); e.step (0);
    }
    { const auto to = [&] (float x) { const Point w (x, 15); e.presetBox.mouseDown (event (e.presetBox, w, w, M::leftButtonModifier, 1)); e.step (0); }; p.usePreset (startPreset); to (225); check (p.preset == 6, "the arrow goes to the next preset"); to (225); check (p.preset == 0, "and around"); to (120); check (e.list.isVisible() && e.list.rows.size() == 8, "the name opens the list"); e.list.setVisible (false); }
}

void pictures (const juce::File& folder)
{
    folder.createDirectory(); const auto song = beat (9 * sec);
    auto snap = [&] (const juce::String& name, float scale, std::function<void (CleanerProcessor&, CleanerEditor&)> then = {})
    {
        CleanerProcessor p; p.setPlayConfigDetails (2, 2, sec, 480); p.prepareToPlay (sec, 480);
        std::unique_ptr<juce::AudioProcessorEditor> made (p.createEditor()); auto& e = *dynamic_cast<CleanerEditor*> (made.get()); e.setSize (CleanerEditor::designWidth, CleanerEditor::designHeight);
        if (then) then (p, e);
        auto b = song; juce::MidiBuffer midi; for (int at = 0; at < b.getNumSamples() - 6000; at += 480) { Buffer view (b.getArrayOfWritePointers(), 2, at, 480); p.processBlock (view, midi); e.step (0.01); }
        e.createComponentSnapshot (e.getLocalBounds(), true, scale);        // the background is drawn once and kept
        juce::Image image; const auto t = juce::Time::getMillisecondCounterHiRes(); for (int i = 0; i < 5; ++i) image = e.createComponentSnapshot (e.getLocalBounds(), true, scale); const double all = (juce::Time::getMillisecondCounterHiRes() - t) / 5;
        const auto t2 = juce::Time::getMillisecondCounterHiRes(); for (int i = 0; i < 5; ++i) e.graph.createComponentSnapshot (e.graph.getLocalBounds(), true, scale); note (name + ": whole window " + f (all) + " ms, moving graph " + f ((juce::Time::getMillisecondCounterHiRes() - t2) / 5) + " ms");
        auto file = folder.getChildFile (name + ".png"); file.deleteFile(); juce::FileOutputStream out (file); juce::PNGImageFormat().writeImageToStream (image, out);
    };
    snap ("open", 2); snap ("panel", 2, [] (CleanerProcessor&, CleanerEditor& e) { e.graph.select (4); });
    snap ("listening", 2, [] (CleanerProcessor& p, CleanerEditor& e) { p.listen(); e.tell (true); });
    snap ("solo", 2, [] (CleanerProcessor& p, CleanerEditor& e) { e.graph.select (4); p.solo = 2; });
    snap ("sidechain", 2, [] (CleanerProcessor& p, CleanerEditor& e) { p.put (0, ParamIDs::sidechain, 1); e.graph.select (1); });
    snap ("gain", 2, [] (CleanerProcessor& p, CleanerEditor& e) { p.put (3, ParamIDs::gain, 3.5f); e.graph.select (8); });
    snap ("zoomed", 2, [] (CleanerProcessor& p, CleanerEditor& e) { p.put (3, ParamIDs::gain, 12); p.put (3, ParamIDs::range, 6); e.graph.select (8); });
    snap ("close", 2, [] (CleanerProcessor& p, CleanerEditor& e) { p.zoom = 2; e.graph.select (4); });
    snap ("deep", 2, [] (CleanerProcessor& p, CleanerEditor& e) { p.put (2, ParamIDs::range, -14); e.graph.select (4); });
    snap ("spectral", 2, [] (CleanerProcessor& p, CleanerEditor& e) { p.usePreset (6); e.graph.select (4); });
    snap ("presets", 2, [] (CleanerProcessor&, CleanerEditor& e) { e.presetBox.onOpen(); });
    snap ("menu", 2, [] (CleanerProcessor&, CleanerEditor& e) { e.graph.select (4); e.graph.onMenu (2, e.graph.place ({ 2 })); });
    snap ("mix", 2, [] (CleanerProcessor& p, CleanerEditor&) { auto* m = p.apvts.getParameter (ParamIDs::mix); m->setValueNotifyingHost (0.6f); for (auto* id : { ParamIDs::input, ParamIDs::output }) p.apvts.getParameter (id)->setValueNotifyingHost (0.7f); });
    snap ("several", 1, [] (CleanerProcessor&, CleanerEditor& e) { e.graph.select (15); });
    snap ("small", 0.6f, [] (CleanerProcessor& p, CleanerEditor& e) { p.put (1, ParamIDs::on, 0); e.graph.select (2); });
}
}

// With no arguments: all checks. sound, listening, hosts or hands: only those. With a folder: pictures.
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; const juce::String what (argc > 1 ? argv[1] : ""); bool known = false;
    for (auto [name, run] : { std::pair { "sound", &sound }, { "listening", &listening }, { "hosts", &hosts }, { "hands", &hands } }) if (what.isEmpty() || what == name) { run(); known = true; }
    if (! known) pictures (juce::File::getCurrentWorkingDirectory().getChildFile (what));
    std::cout << (failures ? juce::String (failures) + " FAILED" : juce::String ("All good")) << std::endl;
    return failures ? 1 : 0;
}
