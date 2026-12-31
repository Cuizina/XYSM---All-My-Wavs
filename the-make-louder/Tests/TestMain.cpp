// Offline checks for The Make 'Er Louderer: runs audio through the plug-in, measures it, times it,
// and renders pictures of the window. Build with -DMAKE_LOUDER_TESTS=ON.
#include <juce_audio_utils/juce_audio_utils.h>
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

int over = 2;        // the oversampling that everything below runs at: 8x, which is what the sound was tuned with

void apply (MakeLouderProcessor& p, const Settings& s)
{
    auto set = [&p] (const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    using namespace ParamIDs;
    set (input, s.input); set (inflate, s.inflate); set (inflateStyle, s.inflateStyle); set (inflateOn, s.inflateOn);
    set (clipGain, s.clipGain); set (clipCeiling, s.clipCeiling); set (clipStyle, s.clipStyle); set (clipOn, s.clipOn);
    set (limitGain, s.limitGain); set (limitCeiling, s.limitCeiling); set (limitStyle, s.limitStyle); set (limitOn, s.limitOn);
    set (clipFirst, s.clipFirst); set (difference, s.difference); set (protect, s.protect); set (output, s.output); set (oversampling, (float) over);
}
Settings off() { Settings s; s.inflateOn = s.clipOn = s.limitOn = false; return s; }
Settings only (int which, float amount, float style = 0.5f)
{
    auto s = off();
    if (which == 0) { s.inflateOn = true; s.inflate = amount; s.inflateStyle = style; }
    if (which == 1) { s.clipOn = true; s.clipGain = amount; s.clipStyle = style; }
    if (which == 2) { s.limitOn = true; s.limitGain = amount; s.limitStyle = style; }
    return s;
}

struct Result { Buffer out; int latency; float whole; };
Result run (const Settings& s, const Buffer& in, double fs = sec, int block = 512, std::function<void (MakeLouderProcessor&, int)> during = {})
{
    MakeLouderProcessor p;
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
    return { out, late, p.whole };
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
// Loudest thing that is not a harmonic of the tone, against the tone.
double aliasAt = 0;
double aliasDb (const Buffer& b, double hz)
{
    auto e = spectrum (b, sec / 2); const double bin = sec / 32768.0; double tone = 0, worst = 0;
    for (size_t i = 8; i < e.size(); ++i)
    {
        const double at = (double) i * bin, k = std::round (at / hz);
        const bool harmonic = k >= 1 && std::abs (at - k * hz) < 8 * bin;
        if (harmonic) { if (k == 1) tone = std::max (tone, e[i]); } else if (at > 30 && at < 20000) { if (e[i] > worst) { worst = e[i]; aliasAt = at; } }
    }
    return 10 * std::log10 (worst / tone + 1e-30);
}
double thdDb (const Buffer& b, double hz)
{
    auto e = spectrum (b, sec / 2); const double bin = sec / 32768.0; double tone = 0, rest = 0;
    for (size_t i = 4; i < e.size(); ++i) (std::abs ((double) i * bin - hz) < 6 * bin ? tone : rest) += e[i];
    return 10 * std::log10 (rest / tone + 1e-30);
}
// How much a steady quiet high tone is wobbled by a loud bass note: sidebands against the tone.
double wobbleDb (const Buffer& b, double hz)
{
    auto e = spectrum (b, sec / 2); const double bin = sec / 32768.0; double tone = 0, side = 0;
    for (size_t i = 0; i < e.size(); ++i) { const double d = std::abs ((double) i * bin - hz); if (d < 6 * bin) tone += e[i]; else if (d < 400) side += e[i]; }
    return 10 * std::log10 (side / tone + 1e-30);
}
Buffer mix (const Buffer& a, const Buffer& b) { Buffer m (a); for (int c = 0; c < 2; ++c) m.addFrom (c, 0, b, c, 0, juce::jmin (a.getNumSamples(), b.getNumSamples())); return m; }
double worstDifference (const Buffer& a, const Buffer& b, int from = 4800) { double m = 0; for (int c = 0; c < 2; ++c) for (int i = from; i < a.getNumSamples() - from; ++i) m = std::max (m, (double) std::abs (a.getSample (c, i) - b.getSample (c, i))); return 20 * std::log10 (m + 1e-12); }
// Peak against loudness: how much the drums stand out.
double crest (const Buffer& b) { return truePeakDb (b) - loudness (b); }

void sound()
{
    const auto song = beat (8 * sec);
    std::cout << "Clean path\n";
    check (worstDifference (run (off(), song).out, song) < -120, "everything off is bit-exact, latency " + juce::String (run (off(), song).latency) + " samples");
    { Settings s; s.limitCeiling = 0; auto quiet = song; quiet.applyGain (0.5f); check (worstDifference (run (s, quiet).out, quiet) < -60, "a new instance leaves a normal mix alone (" + f (worstDifference (run (s, quiet).out, quiet)) + " dB)"); }

    { auto s = off(); s.input = -6; auto down = song; down.applyGain (dbToGain (-6)); check (worstDifference (run (s, song).out, down) < -100, "input gain turns the level down by exactly that much"); }
    {
        Settings s; s.inflate = 0.4f; s.clipGain = s.limitGain = 4; auto full = run (s, song); s.output = -6; auto low = run (s, song);
        full.out.applyGain (dbToGain (-6)); check (worstDifference (low.out, full.out) < -100, "output gain turns the finished sound down by exactly that much");
        check (std::abs (full.whole - low.whole - 6) < 0.05, "the LUFS meter reads after the output (" + f (full.whole) + " to " + f (low.whole) + ")");
    }
    {
        auto same = off(); same.difference = true; const auto nothing = run (same, song).out; check (nothing.getMagnitude (4 * sec, 3 * sec) < 1.0e-4f, "the difference is silent when nothing changes");
        // What is heard plus the untouched sound, at one level, has to be the finished sound again.
        Settings s; s.inflate = 0.4f; s.clipGain = s.limitGain = 4; const auto full = run (s, song).out; s.difference = true; const auto heard = run (s, song).out;
        double xy = 0, xx = 0, off = 0; for (int i = 5 * sec; i < 6 * sec; ++i) { const double x = song.getSample (0, i); xy += x * (full.getSample (0, i) - heard.getSample (0, i)); xx += x * x; }
        for (int i = 5 * sec; i < 6 * sec; ++i) off = std::max (off, std::abs (full.getSample (0, i) - heard.getSample (0, i) - xy / xx * song.getSample (0, i)));
        check (std::abs (gainToDb ((float) (xy / xx)) - (loudness (full) - loudness (song))) < 0.3 && off < 0.02, "the difference is the finished sound less the untouched one, " + f (gainToDb ((float) (xy / xx))) + " dB up to match");
    }
    std::cout << "Inflate\n";
    for (float st : { 0.0f, 0.5f, 1.0f })
    {
        auto o = run (only (0, 1, st), song).out;
        note ("style " + f (st) + ": loudness " + f (loudness (song)) + " to " + f (loudness (o)) + ", peak " + f (truePeakDb (o)) + ", THD 1k -6dB " + f (thdDb (run (only (0, 1, st), sine (997, 0.5f)).out, 997)) + ", bass wobble " + f (wobbleDb (run (only (0, 1, st), mix (sine (45, 0.6f), sine (2000, 0.1f))).out, 2000)));
        check (o.getMagnitude (0, o.getNumSamples()) < 1.06f, "peaks stay around full scale");
        check (loudness (o) > loudness (song) + 1, "louder without the peaks going up");
    }
    { double t[2]; for (int k = 0; k < 2; ++k) t[k] = thdDb (run (only (0, 1, (float) k), sine (997, 0.5f)).out, 997); check (t[0] < t[1] - 20, "Clean adds far fewer harmonics than Thick"); }
    check (aliasDb (run (only (0, 1, 1), sine (5003, 0.9f)).out, 5003) < -90, "no aliasing: " + f (aliasDb (run (only (0, 1, 1), sine (5003, 0.9f)).out, 5003)) + " dB");

    std::cout << "Clip\n";
    for (float st : { 0.0f, 0.7f, 1.0f })
    {
        const auto s = only (1, 6, st); auto o = run (s, song).out;
        note ("style " + f (st) + ": loudness +" + f (loudness (o) - loudness (song)) + ", peak " + f (truePeakDb (o)) + ", alias 5k " + f (aliasDb (run (s, sine (5003, 0.9f)).out, 5003)) + ", alias 11k " + f (aliasDb (run (s, sine (11003, 0.9f)).out, 11003)) + ", THD 45 Hz " + f (thdDb (run (s, sine (45, 0.9f)).out, 45)) + ", THD 1k " + f (thdDb (run (s, sine (997, 0.9f)).out, 997)) + ", bass wobble " + f (wobbleDb (run (s, mix (sine (45, 0.8f), sine (2000, 0.1f))).out, 2000)));
        check (o.getMagnitude (0, o.getNumSamples()) <= 1.0001f, "holds the ceiling with Limit off");
    }
    check (aliasDb (run (only (1, 6, 1), sine (5003, 0.9f)).out, 5003) < -70, "hard clipping stays clean of aliasing");

    std::cout << "Limit\n";
    for (float g : { 3.0f, 6.0f, 10.0f }) for (float st : { 0.0f, 0.5f, 1.0f })
    {
        const auto s = only (2, g, st); auto o = run (s, song).out;
        note ("+" + f (g, 0) + " dB style " + f (st) + ": loudness " + f (loudness (o)) + ", true peak " + f (truePeakDb (o), 2) + ", crest " + f (crest (o)) + ", THD 45 Hz " + f (thdDb (run (s, sine (45, 0.9f)).out, 45)) + ", THD 100 Hz " + f (thdDb (run (s, sine (100, 0.9f)).out, 100)) + ", THD 1k " + f (thdDb (run (s, sine (997, 0.9f)).out, 997)) + ", bass wobble " + f (wobbleDb (run (s, mix (sine (45, 0.8f), sine (2000, 0.1f))).out, 2000)));
        check (truePeakDb (o) <= -0.95, "true peaks stay under the -1 dB ceiling");
    }
    { juce::Random r (2); auto noise = make (3 * sec, [&r] (int i) { return (i / 4800) % 3 == 0 ? r.nextFloat() * 2 - 1 : 0.05f * (r.nextFloat() - 0.5f); }); auto o = run (only (2, 12, 1), noise).out; check (truePeakDb (o) <= -0.7, "worst case, +12 dB of noise bursts: true peak " + f (truePeakDb (o), 2)); }

    std::cout << "Gain and lows\n";
    {   // Gain has to be heard as loudness, and the lows have to stay where they were against the rest.
        // Something already limited to -10 LUFS has little room left: other limiters get 1 to 2 dB there.
        auto ready = only (1, 5, 1); ready.limitOn = true; ready.limitGain = 3; auto dense = run (ready, song).out; dense.applyGain (dbToGain (-1) / dense.getMagnitude (0, dense.getNumSamples()));
        auto lows = [] (const Buffer& b) { const double bin = sec / 32768.0; double low = 0, rest = 0; for (int at = sec; at + 32768 < b.getNumSamples(); at += 32768) { auto e = spectrum (b, at); for (size_t i = 0; i < e.size(); ++i) { const double hz = (double) i * bin; if (hz > 25 && hz < 120) low += e[i]; else if (hz > 300 && hz < 8000) rest += e[i]; } } return 10 * std::log10 (low / rest); };
        const Buffer* mixes[] = { &song, &dense }; const char* names[] = { "beat", "already loud beat" };
        for (int m = 0; m < 2; ++m) for (int which : { 1, 2 })
        {
            auto s = only (which, 5, which == 1 ? 0.7f : 0.5f); s.clipCeiling = -1; auto o = run (s, *mixes[m]).out;
            const double louder = loudness (o) - loudness (*mixes[m]), moved = lows (o) - lows (*mixes[m]);
            const auto name = juce::String (names[m]) + " (" + f (loudness (*mixes[m])) + "), " + (which == 1 ? "Clip" : "Limit") + " +5 dB: ";
            if (which == 2)
            {   // Pushing harder must keep making it louder, all the way up.
                double was = 0; juce::String all; bool rising = true;
                for (float g : { 3.0f, 6.0f, 9.0f, 12.0f }) { const double now = loudness (run (only (2, g), *mixes[m]).out) - loudness (*mixes[m]); all << " " << f (now); rising = rising && now > was + 0.3; was = now; }
                check (rising, juce::String (names[m]) + ", Limit +3 +6 +9 +12 dB adds" + all);
            }
            check (louder > (m == 0 ? 2.8 : 1.2), name + f (louder) + " dB louder"); check (std::abs (moved) < 1.5, name + "lows moved " + f (moved) + " dB against the rest");
        }
    }

    std::cout << "Sides and Protect 808\n";
    {
        // Loud on the left only: the right must come through untouched.
        auto left = song; left.applyGain (0, 0, left.getNumSamples(), 1.0f); left.applyGain (1, 0, left.getNumSamples(), 0.2f);
        for (float st : { 0.0f, 1.0f })
        {
            auto o = run (only (2, 8, st), left).out; auto want = left; want.applyGain (dbToGain (8)); double off = 0;
            for (int i = 4800; i < o.getNumSamples() - 4800; ++i) off = std::max (off, (double) std::abs (o.getSample (1, i) - want.getSample (1, i)));
            check (gainToDb ((float) off) < -80, "limiting the left leaves the right alone (" + f (gainToDb ((float) off)) + " dB)");
        }
        check (thdDb (run (only (2, 12, 0), sine (997, 0.9f)).out, 997) < -70, "Smooth never clips, even at +12 dB");

        auto pure = only (1, 6, 1), kept = pure; kept.protect = true; const auto bass = sine (45, 0.9f);
        const double p = thdDb (run (pure, bass).out, 45), k = thdDb (run (kept, bass).out, 45);
        check (k < p - 15, "Protect 808 keeps a 45 Hz note cleaner: " + f (k) + " against " + f (p) + " dB");
    }

    std::cout << "Together\n";
    for (bool first : { false, true })
    {
        Settings s; s.inflate = 0.5f; s.clipGain = 3; s.clipCeiling = -1; s.limitGain = 3; s.clipFirst = first;
        auto o = run (s, song); note (juce::String (first ? "Clip, Inflate, Limit" : "Inflate, Clip, Limit") + ": " + f (loudness (song)) + " to " + f (loudness (o.out)) + " LUFS, true peak " + f (truePeakDb (o.out), 2) + ", crest " + f (crest (o.out)));
        check (truePeakDb (o.out) <= -0.95, "ceiling holds"); check (std::abs (o.whole - loudness (o.out)) < 0.3, "meter agrees with the sound");
    }
    {   // Same loudness, only the release differs.
        auto hits = [] (const Buffer& x) { double hit = 0, rest = 0; for (int i = 4 * sec; i < 8 * sec; ++i) { const int k = i % (sec / 2); const double e = x.getSample (0, i) * x.getSample (0, i); if (k < 480) hit += e / 480; else if (k > 9600) rest += e / (sec / 2 - 9600); } return 10 * std::log10 (hit / rest); };
        auto to = [&] (float st) { float g = 6; for (int k = 0; k < 9; ++k) g = juce::jlimit (0.0f, 12.0f, g + 1.2f * (float) (-13.2 - loudness (run (only (2, g, st), song).out))); return g; };
        for (float st : { 0.0f, 0.5f, 1.0f }) { const float g = to (st); auto o = run (only (2, g, st), song).out; note ("Limit style " + f (st) + " at " + f (loudness (o)) + " LUFS needs +" + f (g) + " dB; hits over the body " + f (hits (o)) + " dB"); }
    }
    {   // Same loudness, stages sharing the work or Limit alone: which keeps the drums?
        Settings team; team.inflate = 0.4f; team.clipGain = 4; team.clipCeiling = -1; team.limitGain = 2; auto a = run (team, song).out; const double goal = loudness (a);
        float g = 4; for (int k = 0; k < 8; ++k) g = juce::jlimit (0.0f, 12.0f, g + (float) (goal - loudness (run (only (2, g), song).out)));
        auto b = run (only (2, g), song).out; auto drum = [] (const Buffer& x) { double hit = 0, rest = 0; for (int i = 4 * sec; i < 8 * sec; ++i) { const int k = i % (sec / 2); const double e = x.getSample (0, i) * x.getSample (0, i); if (k < 480) hit += e / 480; else if (k > 9600) rest += e / (sec / 2 - 9600); } return 10 * std::log10 (hit / rest); };
        note ("at " + f (goal) + " LUFS, hits over the body: untouched " + f (drum (song)) + ", three stages " + f (drum (a)) + ", Limit alone (+" + f (g) + ") " + f (drum (b)) + " dB");
    }

    { const double l = loudness (sine (997, dbToGain (-23))); check (std::abs (l + 23) < 0.1, "loudness of the standard's test tone, should be -23: " + f (l, 2)); }
    std::cout << "Clicks\n";
    {
        // A steady low tone: anything switched while it plays must not leave a tick up high.
        auto tone = sine (200, 0.3f, 3 * sec);
        auto tick = [&] (std::function<void (MakeLouderProcessor&, int)> change, Settings s) { auto o = run (s, tone, sec, 480, change).out; double m = 0; for (int i = sec; i < 2 * sec; ++i) { const double d = o.getSample (0, i + 2) - 3 * o.getSample (0, i + 1) + 3 * o.getSample (0, i) - o.getSample (0, i - 1); m = std::max (m, std::abs (d)); } return 20 * std::log10 (m + 1e-12); };
        Settings s; s.inflate = 0.6f; s.clipGain = 6; s.clipCeiling = -4; s.limitGain = 3;
        auto flip = [] (const char* id) { return [id] (MakeLouderProcessor& p, int at) { if (at == 72000) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->getValue() > 0.5f ? 0.0f : 1.0f); } }; };
        note ("steady " + f (tick ({}, s)));
        for (auto* id : { ParamIDs::clipFirst, ParamIDs::inflateOn, ParamIDs::clipOn, ParamIDs::limitOn, ParamIDs::clipGain }) { auto after = s; if (juce::String (id) == ParamIDs::clipGain) after.clipGain = 12; const double t = tick (flip (id), s); check (t < std::max (-55.0, tick ({}, after) + 1), juce::String ("no tick when changing ") + id + " (" + f (t) + " dB)"); }
    }

    std::cout << "Oversampling\n";
    {
        Settings push; push.inflate = 0.5f; push.clipGain = 5; push.limitGain = 5; push.clipStyle = 1;
        const char* names[] = { "Off", "4x", "8x", "16x" }; Buffer at8;
        for (int k : { 2, 0, 1, 3 })
        {
            over = k; const auto o = run (push, song); if (k == 2) at8 = o.out; const juce::String name (names[k]);
            check (truePeakDb (o.out) <= -0.95, name + ": the ceiling holds, true peak " + f (truePeakDb (o.out), 2) + ", " + f (o.whole) + " LUFS, latency " + juce::String (o.latency));
            check (worstDifference (run (off(), song).out, song) < -120, name + ": everything off is bit-exact");
            check (std::abs (loudness (o.out) - loudness (at8)) < 0.15, name + ": as loud as 8x");
            note (name + ": alias of a clipped 5 kHz tone " + f (aliasDb (run (only (1, 6, 1), sine (5003, 0.9f)).out, 5003)) + " dB, of 1 kHz " + f (aliasDb (run (only (1, 6, 1), sine (997, 0.9f)).out, 997)) + " dB; Limit +8, 5 kHz " + f (aliasDb (run (only (2, 8, 1), sine (5003, 0.9f)).out, 5003)) + " dB");
            const auto t = juce::Time::getMillisecondCounterHiRes(); run (push, song); const double busy = (juce::Time::getMillisecondCounterHiRes() - t) / 80; const auto u = juce::Time::getMillisecondCounterHiRes(); run (off(), song); note (name + ": " + f (busy, 2) + "% of one core pushed, " + f ((juce::Time::getMillisecondCounterHiRes() - u) / 80, 2) + "% with everything off");
        }
        over = 2;
        {   // Quiet parts let it rest. It has to be back in time when the loud part comes, as if it had never stopped.
            auto parts = song; for (int c = 0; c < 2; ++c) { parts.applyGain (c, 2 * sec, 2 * sec, 0.15f); parts.applyGain (c, 5 * sec, sec, 0.0f); }
            Settings s; auto a = run (s, parts).out; auto loud = run (s, song).out; double worst = 0;
            for (int c = 0; c < 2; ++c) for (int i = 4 * sec + sec / 2; i < 5 * sec - 4800; ++i) worst = std::max (worst, (double) std::abs (a.getSample (c, i) - loud.getSample (c, i)));
            check (gainToDb ((float) worst) < -60, "back from a quiet part in time (" + f (gainToDb ((float) worst)) + " dB)"); check (truePeakDb (a) <= -0.95, "with the ceiling holding");
        }
        {   // Changing it while music plays: no clicks, and the host hears about the new delay.
            auto tone = sine (200, 0.3f, 3 * sec); Settings s; s.inflate = 0.6f; s.clipGain = 6; s.clipCeiling = -4; s.limitGain = 3;
            for (int to : { 0, 1, 3 })
            {
                int late = 0; auto o = run (s, tone, sec, 480, [&] (MakeLouderProcessor& p, int i) { if (i == 72000) { auto* q = p.apvts.getParameter (ParamIDs::oversampling); q->setValueNotifyingHost (q->convertTo0to1 ((float) to)); late = p.getLatencySamples(); } }).out;
                over = to; const int now = run (s, tone).latency; over = 2; double m = 0; for (int i = sec; i < 2 * sec; ++i) m = std::max (m, (double) std::abs (o.getSample (0, i + 2) - 3 * o.getSample (0, i + 1) + 3 * o.getSample (0, i) - o.getSample (0, i - 1)));
                check (20 * std::log10 (m + 1e-12) < -55, juce::String ("no tick when going from 8x to ") + names[to] + " (" + f (20 * std::log10 (m + 1e-12)) + " dB)"); check (late == now, "and its delay is passed on");
            }
        }
        {   // New ones start at Off. A song from before there was a choice stays at 8x.
            MakeLouderProcessor p; auto choice = [] (MakeLouderProcessor& q) { return juce::roundToInt (q.apvts.getRawParameterValue (ParamIDs::oversampling)->load()); }; check (choice (p) == 0, "starts at Off");
            juce::MemoryBlock kept; p.getStateInformation (kept); auto xml = juce::AudioProcessor::getXmlFromBinary (kept.getData(), (int) kept.getSize());
            xml->removeChildElement (xml->getChildByAttribute ("id", ParamIDs::oversampling), true); juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
            MakeLouderProcessor q; q.setPlayConfigDetails (2, 2, sec, 480); q.prepareToPlay (sec, 480); q.setStateInformation (old.getData(), (int) old.getSize()); over = 2; check (choice (q) == 2 && q.getLatencySamples() == run (off(), sine (200, 0.3f, sec)).latency, "a song from 1.3.2 opens at 8x, with its delay");
            q.setStateInformation (kept.getData(), (int) kept.getSize()); check (choice (q) == 0, "one saved at Off opens at Off");
            for (int k = 0; k < 4; ++k) { auto* c = p.apvts.getParameter (ParamIDs::oversampling); c->setValueNotifyingHost (c->convertTo0to1 ((float) k)); p.getStateInformation (kept); q.setStateInformation (kept.getData(), (int) kept.getSize()); if (choice (q) != k) check (false, "is saved with the song"); }
        }
    }

    std::cout << "Rates and blocks\n";
    for (int k : { 0, 2, 3 }) for (double fs : { 44100.0, 88200.0, 96000.0, 192000.0 }) for (int block : { 1, 33, 1024 })
    {
        if (block == 1 && (fs > 50000 || k == 3)) continue;
        over = k;
        Settings s; s.inflate = 0.5f; s.clipGain = 6; s.limitGain = 6; auto o = run (s, sine (440, 0.8f, 40000, fs), fs, block).out;
        const float m = o.getMagnitude (0, 40000); check (m > 0.5f && m <= dbToGain (-1) + 0.001f, f (fs, 0) + " Hz, blocks of " + juce::String (block) + ": peak " + f (gainToDb (m), 2));
    }
    over = 2;
    std::cout << "Speed\n";
    { Settings s; s.inflate = 0.5f; s.clipGain = 6; s.limitGain = 6; const auto t = juce::Time::getMillisecondCounterHiRes(); run (s, song); const double pc = (juce::Time::getMillisecondCounterHiRes() - t) / 80.0; check (pc < 15, f (pc, 2) + "% of one core at 48 kHz stereo"); }
}

// Drags on the window itself: edges, length of the wave, order, and what is saved with the song.
void hands()
{
    std::cout << "Window\n";
    MakeLouderProcessor p; std::unique_ptr<juce::AudioProcessorEditor> made (p.createEditor()); auto& e = *dynamic_cast<MakeLouderEditor*> (made.get());
    e.setSize (MakeLouderEditor::designWidth, 800);
    StageView* view[3] = {}; for (auto* c : e.getChildComponent (0)->getChildren()) if (auto* s = dynamic_cast<StageView*> (c)) view[s->which] = s;
    auto* page = view[0]->getParentComponent();
    auto source = juce::Desktop::getInstance().getMainMouseSource(); const auto now = juce::Time::getCurrentTime();
    auto event = [&] (juce::Component& s, juce::Point<float> at, juce::Point<float> from)
    { return juce::MouseEvent (source, at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &s, &s, now, from, now, 1, at != from); };
    auto drag = [&] (int which, juce::Point<float> from, juce::Point<float> by)     // on the page, in ten steps
    {
        auto& s = from.y < 146 ? (juce::Component&) view[which]->head : *view[which]; auto local = [&] (juce::Point<float> q) { return s.getLocalPoint (page, q); };
        const auto down = local (from); s.mouseDown (event (s, down, down));
        for (int i = 1; i <= 10; ++i) { const auto at = local (from + by * (0.1f * (float) i)); s.mouseDrag (event (s, at, at - by * (0.1f * (float) i))); e.step (0); }
        const auto end = local (from + by); s.mouseUp (event (s, end, end)); e.step (0);
    };
    auto twice = [&] (int which, juce::Point<float> at) { auto& s = *view[which]; const auto q = s.getLocalPoint (page, at); s.mouseDoubleClick (event (s, q, q)); e.step (0); };
    auto edge = [&] (int which) { return juce::Point<float> ((float) view[which]->getRight() - 3, 400); };
    auto widths = [&] { return juce::String (view[0]->getWidth()) + " " + juce::String (view[1]->getWidth()) + " " + juce::String (view[2]->getWidth()); };
    auto tiled = [&] { return view[0]->getWidth() + view[1]->getWidth() + view[2]->getWidth() == 1080; };

    auto feel = [&] (int which) { for (auto* c : view[which]->getChildren()) if (auto* f = dynamic_cast<Fader*> (c)) if (f->kind == Fader::feel) return f->getWidth(); return 0; };
    {
        const int usual[] = { feel (0), feel (1), feel (2) }; bool longer = false, shorter = false;
        for (int which : { 0, 1, 2 }) for (float wide = 262; wide <= 556; wide += 7)
        {
            for (auto& w : p.width) w = (1080 - wide) / 2;
            p.width[which] = wide; e.step (0); longer = longer || feel (which) > usual[which] + 1; shorter = shorter || feel (which) < usual[which];
        }
        for (auto& w : p.width) w = 360;
        e.step (0); check (! longer && shorter, "a character slider gets shorter with its panel but never longer");
    }
    drag (0, edge (0), { 90, 0 }); check (std::abs (view[0]->getWidth() - 450) < 2 && std::abs (view[1]->getWidth() - view[2]->getWidth()) < 2 && tiled(), "an edge dragged out widens one and narrows the others alike (" + widths() + ")");
    drag (0, edge (0), { 900, 0 }); check (view[0]->getWidth() == 556 && view[1]->getWidth() == 262 && tiled(), "and stops while the others still fit (" + widths() + ")");
    twice (0, edge (0)); check (view[0]->getWidth() == 360 && view[1]->getWidth() == 360, "a double-click makes them equal again");
    drag (2, { (float) view[2]->getX() + 94, 400 }, { -90, 0 }); check (std::abs (view[2]->getWidth() - 450) < 2 && tiled(), "Limit widens from its left edge (" + widths() + ")");
    twice (2, { (float) view[2]->getX() + 94, 400 });
    const auto middle = edge (1); drag (1, middle, { 40, 0 }); check (std::abs (edge (1).x - middle.x - 40) < 2, "the middle one's edge stays under the mouse (" + widths() + ")");

    drag (1, { (float) view[1]->getX() + 110, 500 }, { 0, -90 }); check (std::abs (p.stretch[1] - 2) < 0.05f && p.stretch[0] == 1.0f, "dragging the scale up makes that wave longer (" + f (p.stretch[1]) + "x)");
    drag (2, { (float) view[2]->getX() + 110, 600 }, { 0, -400 }); check (p.stretch[2] == 4.0f, "up to 4x"); twice (2, { (float) view[2]->getX() + 110, 400 }); check (p.stretch[2] == 1.0f, "and a double-click puts it back");
    drag (0, { (float) view[0]->head.getX() + 60, 120 }, { 400, 0 }); check (p.apvts.getRawParameterValue (ParamIDs::clipFirst)->load() > 0.5f && view[1]->getX() < view[0]->getX() && tiled(), "with uneven widths, Inflate still drags past Clip");

    {   // The box is the sum of what the three panels say.
        MakeLouderProcessor q; std::unique_ptr<juce::AudioProcessorEditor> window (q.createEditor()); auto& w = *dynamic_cast<MakeLouderEditor*> (window.get());
        q.setPlayConfigDetails (2, 2, sec, 480); q.prepareToPlay (sec, 480); const auto song = beat (3 * sec);
        MeterView* box = nullptr; StageView* lift = nullptr;
        for (auto* c : w.getChildComponent (0)->getChildren()) { if (auto* m = dynamic_cast<MeterView*> (c)) box = m; if (auto* v = dynamic_cast<StageView*> (c)) if (v->which == 0) lift = v; }
        auto read = [&] (const Settings& s)
        {
            apply (q, s); q.reset(); auto b = song; juce::MidiBuffer midi;
            for (int at = 0; at < b.getNumSamples(); at += 480) { Buffer part (b.getArrayOfWritePointers(), 2, at, 480); q.processBlock (part, midi); w.step (0.01); }
            w.step (0); return box->added;
        };
        Settings s; check (read (s) == 0, "the box reads 0 with nothing dialled in");
        s.limitGain = 5; check (std::abs (read (s) - 5) < 0.001, "+5 on Limit adds exactly 5 to the box");
        s.clipGain = 3; s.clipCeiling = -1; check (std::abs (read (s) - 8) < 0.001, "and +3 on Clip adds 3 more, whatever its ceiling");
        s.inflate = 0.5f; const float all = read (s); check (lift->added() > 0.5f && std::abs (all - 8 - lift->added()) < 0.001, "Inflate adds what its own panel says (" + f (lift->added()) + ", box " + f (all) + ")");
        s.output = -6; check (std::abs (read (s) - all) < 0.001, "the output leaves the box alone");
        s.inflateOn = s.limitOn = false; check (std::abs (read (s) - 3) < 0.001, "a panel that is off counts nothing");
    }
    {   // Presets.
        MakeLouderProcessor q; auto now = [&] (const char* id) { return q.apvts.getRawParameterValue (id)->load(); }; bool zero = true, kept = true, named = true;
        std::unique_ptr<juce::AudioProcessorEditor> window (q.createEditor()); auto& w = *dynamic_cast<MakeLouderEditor*> (window.get());
        Settings loud; loud.inflate = 0.8f; loud.clipGain = 9; loud.limitGain = 7; loud.clipCeiling = -3; loud.limitCeiling = -2; loud.input = 1; loud.output = -4; loud.clipFirst = true;
        for (int i = 0; i < presetCount; ++i)
        {
            apply (q, loud); q.usePreset (i); const auto& t = presets[i]; using namespace ParamIDs;
            zero = zero && now (ParamIDs::inflate) == 0 && now (clipGain) == 0 && now (limitGain) == 0;
            kept = kept && std::abs (now (clipCeiling) + 3) < 0.01f && std::abs (now (limitCeiling) + 2) < 0.01f && std::abs (now (input) - 1) < 0.01f && std::abs (now (output) + 4) < 0.01f && now (clipFirst) > 0.5f;
            named = named && ! q.presetChanged() && (now (inflateOn) > 0.5f) == t.inflateOn && (now (clipOn) > 0.5f) == t.clipOn && (now (limitOn) > 0.5f) == t.limitOn && (now (protect) > 0.5f) == t.protect;
        }
        check (presetCount <= 10 && zero, "every preset starts with Inflate at 0% and both gains at 0"); check (kept, "and leaves input, output, ceilings and order alone"); check (named, "and switches the right panels on");
        auto* gain = q.apvts.getParameter (ParamIDs::limitGain); gain->setValueNotifyingHost (0.3f); check (! q.presetChanged(), "turning up a gain keeps the preset's name");
        q.apvts.getParameter (ParamIDs::limitStyle)->setValueNotifyingHost (0.9f); check (q.presetChanged(), "moving a character slider marks it as changed");
        const auto time = juce::Time::getCurrentTime(); auto source = juce::Desktop::getInstance().getMainMouseSource();
        auto click = [&] (juce::Component& c, float x, float y) { const juce::MouseEvent e (source, { x, y }, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &c, &c, time, { x, y }, time, 1, false); c.mouseDown (e); c.mouseUp (e); w.step (0); };
        click (w.presetBox, 210, 15); check (q.preset == 0, "the right arrow goes round to the first"); click (w.presetBox, 10, 15); check (q.preset == presetCount - 1, "and the left arrow back to the last");
        click (w.presetBox, 110, 15); check (w.presetMenu.isVisible(), "a click in the middle opens the list"); click (w.presetMenu, 685, 70 + 33 * 3 + 10); check (q.preset == 3 && ! w.presetMenu.isVisible(), "a click on a name picks it and closes the list");
        click (w.presetBox, 110, 15); click (w.presetMenu, 100, 500); check (q.preset == 3 && ! w.presetMenu.isVisible(), "a click elsewhere just closes it");
        juce::MemoryBlock kin; q.getStateInformation (kin); MakeLouderProcessor again; again.setStateInformation (kin.getData(), (int) kin.getSize()); check (again.preset == 3 && ! again.presetChanged(), "the preset is saved with the song");
        // Stepping through them while music plays must not click.
        MakeLouderProcessor live; live.setPlayConfigDetails (2, 2, sec, 480); live.prepareToPlay (sec, 480); auto tone = sine (200, 0.3f, 3 * sec); juce::MidiBuffer midi; double tick = 0;
        for (int at = 0, n = 0; at < tone.getNumSamples(); at += 480, ++n) { if (n > 50 && n % 20 == 0) live.usePreset (n / 20 % presetCount); Buffer part (tone.getArrayOfWritePointers(), 2, at, 480); live.processBlock (part, midi); }
        for (int i = sec / 2; i < 3 * sec - 2; ++i) tick = std::max (tick, (double) std::abs (tone.getSample (0, i + 1) - 3 * tone.getSample (0, i) + 3 * tone.getSample (0, i - 1) - tone.getSample (0, i - 2)));
        check (gainToDb ((float) tick) < -55, "no tick when stepping through them (" + f (gainToDb ((float) tick)) + " dB)");
    }
    {   // Songs from before 1.3.1 may have been saved with the old bypass on.
        MakeLouderProcessor plain, old; Settings s; s.clipGain = 4; s.limitGain = 3; apply (plain, s); apply (old, s);
        old.apvts.getParameter ("bypass")->setValueNotifyingHost (1);
        juce::MemoryBlock song; old.getStateInformation (song); MakeLouderProcessor opened; opened.setStateInformation (song.getData(), (int) song.getSize());
        auto play = [] (MakeLouderProcessor& q) { q.setPlayConfigDetails (2, 2, sec, 512); q.prepareToPlay (sec, 512); auto b = beat (2 * sec); juce::MidiBuffer midi; for (int at = 0; at + 512 <= b.getNumSamples(); at += 512) { Buffer part (b.getArrayOfWritePointers(), 2, at, 512); q.processBlock (part, midi); } return b; };
        check (opened.apvts.getRawParameterValue ("bypass")->load() > 0.5f && worstDifference (play (opened), play (plain)) < -120, "a song saved with the old bypass on plays normally");
    }

    {   // Putting graphs away.
        for (auto& w : p.width) w = 360; e.step (0);
        auto click = [&] (int which, juce::Point<float> at) { drag (which, at, {}); };
        auto title = [&] (int which) { return juce::Point<float> ((float) (view[which]->head.nameX() + 20), 116); };
        for (auto& w : p.width) w = 360;
        auto apart = [&]        // the names never touch, and stay in their row
        {
            StageView* row[3] = { view[0], view[1], view[2] }; std::sort (row, row + 3, [] (auto* a, auto* b) { return a->head.getX() < b->head.getX(); });
            return row[0]->head.getX() >= 78 && row[0]->head.getRight() <= row[1]->head.getX() + 4 && row[1]->head.getRight() <= row[2]->head.getX() + 4 && row[2]->head.getRight() <= 1162 && row[0]->slot() == 0 && row[2]->slot() == 2;
        };
        auto order = [&] { return p.apvts.getRawParameterValue (ParamIDs::clipFirst)->load() > 0.5f; };
        click (2, title (2)); check (p.folded[2] && view[2]->getWidth() == 360 && tiled(), "a click on a name puts the graph away and leaves its space");
        click (1, edge (1)); check (view[2]->getWidth() == 0 && view[1]->getWidth() == 720 && view[0]->getWidth() == 360 && apart(), "a click on another graph's edge takes the space (" + widths() + ")");
        twice (1, edge (1)); check (view[2]->getWidth() == 0 && view[0]->getWidth() == 540 && view[1]->getWidth() == 540, "a double-click shares it (" + widths() + ")");
        drag (0, edge (0), { -200, 0 }); check (view[0]->getWidth() == 340 && view[2]->getWidth() == 200 && view[1]->getWidth() == 540 && tiled() && apart(), "an edge still drags (" + widths() + ")");
        drag (0, edge (0), { 90, 0 }); check (view[0]->getWidth() == 430 && view[2]->getWidth() == 110 && apart(), "and stops anywhere under the name (" + widths() + ")");
        click (2, title (2)); check (! p.folded[2] && view[2]->getWidth() == 360 && view[0]->getWidth() >= 262 && tiled(), "the same click brings it back with room to see it (" + widths() + ")");
        const bool before = order(); drag (0, title (0), { 5, 0 }); check (p.folded[0] && order() == before, "a click with a shaky hand is a click"); click (0, title (0));
        drag (0, title (0), { before ? -400.0f : 400.0f, 0 }); check (! p.folded[0] && order() != before, "a drag by the name swaps and doesn't put away"); drag (0, title (0), { before ? 400.0f : -400.0f, 0 }); check (order() == before, "and back");
        for (int i : { 0, 1, 2 }) click (i, title (i)); check (p.folded[0] && p.folded[1] && p.folded[2] && tiled(), "all three can go"); for (int i : { 0, 1, 2 }) click (i, title (i)); check (! p.folded[0] && ! p.folded[1] && ! p.folded[2] && tiled(), "and come back");
        for (int one : { 0, 1, 2 }) for (int two : { 0, 1, 2 }) if (one != two)      // the third graph alone, full width
        {
            const int third = 3 - one - two; click (one, title (one)); click (two, title (two));
            click (third, third == 2 ? juce::Point<float> ((float) view[2]->getX() + 94, 400) : edge (third)); check (view[third]->getWidth() == 1080 && apart(), "graph " + juce::String (third) + " goes under both names");
            for (bool first : { true, false }) { const int d = third == 0 ? 1 : 0; const auto o = order(); drag (d, title (d), { (d == 0) == o ? -500.0f : 500.0f, 0 }); check (order() != o && p.folded[d] && apart(), first ? "a name still swaps" : "and swaps back"); }
            click (one, title (one)); click (two, title (two)); for (auto& w : p.width) w = 360;
            e.step (0);
        }
        click (0, title (0)); click (1, edge (1)); check (p.folded[0] && view[0]->getWidth() == 0 && view[1]->getWidth() == 720 && apart(), "ready to save with one put away");
    }

    juce::MemoryBlock saved; p.getStateInformation (saved); MakeLouderProcessor again; again.setStateInformation (saved.getData(), (int) saved.getSize());
    check (std::abs (again.width[1] - p.width[1]) < 0.01f && again.folded[0] && ! again.folded[1] && std::abs (again.stretch[1] - p.stretch[1]) < 0.01f && again.apvts.getRawParameterValue (ParamIDs::clipFirst)->load() > 0.5f, "widths, length and order are saved with the song");
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize()))
    {   // up to 1.3.1 the zoom was in height
        xml->removeAttribute ("stretch1"); xml->setAttribute ("zoom1", 6); juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
        MakeLouderProcessor third; third.setStateInformation (old.getData(), (int) old.getSize()); check (third.stretch[1] == 1.0f, "a song saved with the old zoom opens at normal length");
    }
}

void pictures (const juce::File& folder)
{
    folder.createDirectory();
    auto snap = [&] (const juce::String& name, const Settings& s, float scale, std::function<void (MakeLouderProcessor&)> before = {})
    {
        MakeLouderProcessor p; apply (p, s); if (before) before (p); p.setPlayConfigDetails (2, 2, sec, 480); p.prepareToPlay (sec, 480);
        std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); e->setSize (MakeLouderEditor::designWidth, 800);
        auto song = beat (26 * sec); song.applyGain (0.85f); juce::MidiBuffer midi;
        for (int at = 0; at < song.getNumSamples(); at += 480) { Buffer view (song.getArrayOfWritePointers(), 2, at, 480); p.processBlock (view, midi); dynamic_cast<MakeLouderEditor*> (e.get())->step (0.01); }
        dynamic_cast<MakeLouderEditor*> (e.get())->step (0.0);
        if (name == "away-gliding") { p.folded[0] = false; p.folded[2] = true; dynamic_cast<MakeLouderEditor*> (e.get())->step (0.05); }
        if (name == "info") dynamic_cast<MakeLouderEditor*> (e.get())->showInfo();
        if (name == "menu") { auto& m = dynamic_cast<MakeLouderEditor*> (e.get())->presetMenu; m.point (3); m.setVisible (true); m.toFront (false); }
        if (name == "oversampling") { auto& o = dynamic_cast<MakeLouderEditor*> (e.get())->oversampling; o.card.setVisible (true); o.card.toFront (false); }
        if (name == "difference") dynamic_cast<MakeLouderEditor*> (e.get())->listen.timerCallback();
        e->createComponentSnapshot (e->getLocalBounds(), true, scale);        // the background is drawn once and kept
        const auto t = juce::Time::getMillisecondCounterHiRes(); auto image = e->createComponentSnapshot (e->getLocalBounds(), true, scale);
        note (name + ": full repaint " + f (juce::Time::getMillisecondCounterHiRes() - t) + " ms");
        auto file = folder.getChildFile (name + ".png"); file.deleteFile(); juce::FileOutputStream out (file); juce::PNGImageFormat().writeImageToStream (image, out);
    };
    Settings s; s.inflate = 0.45f; s.clipGain = 3; s.clipCeiling = -2; s.limitGain = 3; s.input = 2; snap ("all-on", s, 2);
    auto stage = [] (MakeLouderProcessor& p) { const float was[] = { 0.45f, 0.25f, 0.25f }; p.usePreset (1); int i = 0; for (auto* id : { ParamIDs::inflate, ParamIDs::clipGain, ParamIDs::limitGain }) p.apvts.getParameter (id)->setValueNotifyingHost (was[i++]); };
    snap ("preset", s, 2, stage); snap ("menu", s, 2, stage); snap ("longest", s, 1, [] (MakeLouderProcessor& p) { p.usePreset (3); p.apvts.getParameter (ParamIDs::clipStyle)->setValueNotifyingHost (0); });
    snap ("info", s, 2); over = 0; snap ("oversampling", s, 2); over = 2;
    snap ("away", s, 2, [] (MakeLouderProcessor& p) { p.folded[0] = true; });
    snap ("away-filled", s, 2, [] (MakeLouderProcessor& p) { p.folded[0] = true; p.width[0] = 0; p.width[1] = 720; });
    snap ("away-two", s, 2, [] (MakeLouderProcessor& p) { p.folded[1] = p.folded[2] = true; p.width[1] = p.width[2] = 0; p.width[0] = 1080; });
    snap ("away-middle", s, 2, [] (MakeLouderProcessor& p) { p.folded[1] = true; p.width[1] = 0; p.width[0] = p.width[2] = 540; });
    snap ("away-first-two", s, 2, [] (MakeLouderProcessor& p) { p.folded[0] = p.folded[1] = true; p.width[0] = p.width[1] = 0; p.width[2] = 1080; });
    snap ("away-last", s, 2, [] (MakeLouderProcessor& p) { p.folded[2] = true; p.width[2] = 0; p.width[1] = 720; });
    snap ("away-gliding", s, 2, [] (MakeLouderProcessor& p) { p.folded[0] = true; });
    snap ("away-all", s, 2, [] (MakeLouderProcessor& p) { for (auto& f : p.folded) f = true; });
    for (int by : { 2, 4 }) snap ("long-" + juce::String (by), s, 2, [by] (MakeLouderProcessor& p) { for (auto& z : p.stretch) z = (float) by; });
    auto wide = [] (int one) { return [one] (MakeLouderProcessor& p) { for (int i = 0; i < 3; ++i) p.width[i] = i == one ? 556.0f : 262.0f; p.stretch[one] = 3; }; };
    s.output = -3; snap ("wide-inflate", s, 2, wide (0)); snap ("wide-clip", s, 2, wide (1)); snap ("wide-limit", s, 2, wide (2)); s.output = 0;
    s.clipFirst = true; snap ("clip-first", s, 1);
    s.clipFirst = false; s.clipOn = false; snap ("clip-off", s, 1);
    s.clipOn = true; s.difference = true; snap ("difference", s, 2);
    snap ("new", Settings(), 1);
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) sound();
    hands();
    if (argc > 1) pictures (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    std::cout << (failures ? juce::String (failures) + " FAILED" : juce::String ("All good")) << std::endl;
    return failures ? 1 : 0;
}
