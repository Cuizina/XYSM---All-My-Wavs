// Offline checks. Run without arguments for the sound checks, or with a folder name to also draw the window into it.
// Anything after the folder puts small copies of the pictures in the log as well, as text (base64), for when only the log can be read.
#include <iomanip>
#include <iostream>
#include <thread>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginEditor.h"
#include "PluginProcessor.h"

namespace
{
int failed = 0;
void check (bool ok, const juce::String& what) { std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl; failed += ok ? 0 : 1; }
void title (const char* t) { std::cout << "\n" << t << std::endl; }
double dB (double v) { return 20 * std::log10 (std::max (1e-9, v)); }
juce::String n1 (double v) { return juce::String (v, 1); }

using Buffer = juce::AudioBuffer<float>;
Buffer silence (double seconds, double fs, int channels = 2) { Buffer b (channels, (int) (seconds * fs)); b.clear(); return b; }
Buffer click (double seconds, double fs, int channels = 2) { auto b = silence (seconds, fs, channels); for (int c = 0; c < juce::jmin (2, channels); ++c) b.setSample (c, 0, 0.9f); return b; }
Buffer noise (double seconds, double fs, float level, double stops = 1e9)
{
    auto b = silence (seconds, fs); juce::Random r (7);
    for (int i = 0; i < b.getNumSamples() && i < stops * fs; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, level * (r.nextFloat() * 2 - 1));
    return b;
}
// Falls towards the highs, like music does.
Buffer pink (double seconds, double fs, float level, double stops) { auto b = noise (seconds, fs, level * 4, stops); for (int c = 0; c < 2; ++c) { float a = 0, d = 0; for (int i = 0; i < b.getNumSamples(); ++i) { const float x = b.getSample (c, i); a += 0.03f * (x - a); d += 0.4f * (x - d); b.setSample (c, i, a + 0.12f * d + 0.03f * x); } } return b; }
double rms (const Buffer& b, double from, double to, double fs, int c = 0) { const int a = (int) (from * fs), z = juce::jmin (b.getNumSamples(), (int) (to * fs)); return b.getRMSLevel (c, a, z - a); }
bool clean (const Buffer& b, float most = 8) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > most) return false; return true; }
bool same (const Buffer& a, const Buffer& b) { for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) if (! juce::exactlyEqual (a.getSample (c, i), b.getSample (c, i))) return false; return true; }

struct Rig : ShReverbProcessor
{
    double fs; int block;
    explicit Rig (double rate = 48000, int size = 256) : fs (rate), block (size) { for (int i = 0; i < 3; ++i) { choosePreset (i, 0); put (ID::of (i, ID::on), 0); put (ID::of (i, ID::delay), 0); put (ID::of (i, ID::width), 0); } setRateAndBufferSizeDetails (fs, block); prepareToPlay (fs, block); }
    Rig& only (int room, bool withDry = false) { for (int i = 0; i < 3; ++i) put (ID::of (i, ID::on), i == room ? 1.0f : 0.0f); put (ID::dry, withDry ? 1.0f : 0.0f); return *this; }
    Rig& with (const char* id, float v) { put (id, v); return *this; }
    void run (Buffer& b, std::function<void (double)> each = {})
    {
        juce::MidiBuffer midi;
        for (int at = 0; at < b.getNumSamples(); at += block)
        {
            if (each) each (at / fs);
            const int n = juce::jmin (block, b.getNumSamples() - at); Buffer part (b.getArrayOfWritePointers(), b.getNumChannels(), at, n); processBlock (part, midi);
        }
    }
};

// Seconds to fall by 60 dB, from the energy still to come (Schroeder), in one band.
double decay (const Buffer& b, double fs, double hz)
{
    const int n = b.getNumSamples(); std::vector<double> left ((size_t) n + 1, 0.0); std::vector<float> x (b.getReadPointer (0), b.getReadPointer (0) + n);
    for (int pass = 0; pass < 2; ++pass) { juce::IIRFilter f; f.setCoefficients (juce::IIRCoefficients::makeBandPass (fs, hz, 1.4)); f.processSamples (x.data(), n); }
    for (int i = n; --i >= 0;) left[(size_t) i] = left[(size_t) i + 1] + (double) x[(size_t) i] * x[(size_t) i];
    int a = 0, z = 0; for (int i = 0; i < n; ++i) { const double d = 10 * std::log10 (left[(size_t) i] / left[0] + 1e-30); if (d > -5) a = i; if (d > -30) z = i; }
    return (z - a) / fs * 60 / 25;
}

void dry()
{
    title ("The dry sound");
    auto in = noise (1, 48000, 0.5f), b = in; { Rig r; r.run (b); check (same (in, b), "every reverb off: what goes in comes out, bit for bit"); }
    // How much dry is left follows the highest Mix among the reverbs that are on.
    const auto play = [&] (std::array<float, 3> mix, bool withDry, std::array<bool, 3> on = { true, true, true }) { auto b = in; Rig r; for (int i = 0; i < 3; ++i) { r.put (ID::of (i, ID::on), on[(size_t) i] ? 1.0f : 0.0f); r.put (ID::of (i, ID::mix), mix[(size_t) i]); r.put (ID::of (i, ID::duck), 0); r.put (ID::of (i, ID::move), 0); } r.put (ID::dry, withDry ? 1.0f : 0.0f); r.prepareToPlay (48000, 256); r.run (b); return b; };
    const auto left = [&] (std::array<float, 3> mix, std::array<bool, 3> on) { const auto with = play (mix, true, on), without = play (mix, false, on); double most = 0, least = 9; for (int i = 4800; i < in.getNumSamples(); ++i) { const double x = in.getSample (0, i); if (std::abs (x) < 0.2) continue; const double g = (with.getSample (0, i) - without.getSample (0, i)) / x; most = std::max (most, g); least = std::min (least, g); } return most - least < 1e-4 ? most : -1.0; };
    check (std::abs (left ({ 0.8f, 0.3f, 0.5f }, { true, true, true }) - 0.2) < 1e-4, "Mix at 80, 30 and 50%: 20% of the dry is left, otherwise untouched");
    check (std::abs (left ({ 0.4f, 1.0f, 0.1f }, { true, false, true }) - 0.6) < 1e-4, "a reverb that's off doesn't count");
    for (int i = 0; i < 3; ++i) { std::array<float, 3> m { 0.2f, 0.2f, 0.2f }; m[(size_t) i] = 1; check (std::abs (left (m, { true, true, true })) < 1e-5, juce::String (ID::roomNames[i]) + " at 100%: no dry at all"); }
    { const auto all = play ({ 0.5f, 0.5f, 0.5f }, false); const Buffer one[] { play ({ 0.5f, 0, 0 }, false, { true, false, false }), play ({ 0, 0.5f, 0 }, false, { false, true, false }), play ({ 0, 0, 0.5f }, false, { false, false, true }) }; double worst = 0; for (int i = 0; i < in.getNumSamples(); ++i) worst = std::max (worst, (double) std::abs (all.getSample (0, i) - one[0].getSample (0, i) - one[1].getSample (0, i) - one[2].getSample (0, i)));
      check (worst < 1e-5, "together they're exactly the three alone added up, so none of them hears another"); }
    auto mute = in; { Rig r; r.with ("dry", 0); r.prepareToPlay (48000, 256); r.run (mute); check (rms (mute, 0.2, 1, 48000) < 1e-6, "Dry off and nothing on: silence"); }
}

void lengths()
{
    title ("Size is the real length");
    struct Try { int room; float seconds; }; const Try tries[] = { { 0, 0.2f }, { 0, 0.75f }, { 0, 1.8f }, { 1, 0.6f }, { 1, 2.0f }, { 1, 6.0f }, { 1, 15.0f }, { 2, 3.0f }, { 2, 10.0f }, { 2, 30.0f } };
    for (const auto& t : tries)
        for (const double fs : { 44100.0, 96000.0 })
        {
            if (fs > 50000 && t.seconds > 3) continue;
            auto b = click (0.2 + t.seconds * 1.1, fs); Rig r (fs); r.only (t.room).with ((juce::String (ID::rooms[t.room]) + "Size").toRawUTF8(), t.seconds).with ((juce::String (ID::rooms[t.room]) + "Duck").toRawUTF8(), 0).with ((juce::String (ID::rooms[t.room]) + "Color").toRawUTF8(), 0.5f).with ((juce::String (ID::rooms[t.room]) + "Presence").toRawUTF8(), 0).with (ID::sheen, 0); r.prepareToPlay (fs, 256); r.run (b);
            const double s = decay (b, fs, 1000); check (std::abs (s / t.seconds - 1) < 0.17, juce::String (ID::roomNames[t.room]) + " at " + juce::String (t.seconds, 2) + " s, " + n1 (fs / 1000) + " kHz: " + juce::String (s, 2) + " s");
        }
    check (Rig::longest (0) < Rig::longest (1) && Rig::longest (1) < Rig::longest (2), "Shadow's longest is shorter than Shade's, and Shade's than Sheen's");
}

void delayAndWidth()
{
    title ("Delay and Width");
    const double fs = 48000;
    for (int room = 0; room < 3; ++room)
    {
        const juce::String name (ID::roomNames[room]);
        const auto play = [&] (Buffer b, float delay, float width) { Rig r; r.only (room); r.put (ID::of (room, ID::delay), delay); r.put (ID::of (room, ID::width), width); r.put (ID::of (room, ID::duck), 0); r.put (ID::of (room, ID::mix), 1); r.put (ID::of (room, ID::size), room == 0 ? 0.6f : 2.0f); r.prepareToPlay (fs, 256); r.run (b); return b; };
        const auto first = [] (const Buffer& b) { for (int i = 0; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > 1e-3f) return i; return -1; };
        const auto now = play (click (1.5, fs), 0, 0), later = play (click (1.5, fs), 0.25f, 0); const double late = (first (later) - first (now)) / fs * 1000;
        check (first (now) >= 0 && std::abs (late - 250) < 3 && later.getMagnitude (0, 11990) < 1e-6f, name + ": Delay at 250 ms starts the reverb " + n1 (late) + " ms later, silent until then");
        const auto look = [&] (const Buffer& b, double sign) { double e = 0; for (int i = 48000; i < 96000; ++i) { const double v = b.getSample (0, i) + sign * b.getSample (1, i); e += v * v; } return std::sqrt (e); };
        const auto in = noise (2, fs, 0.25f), plain = play (in, 0, 0), half = play (in, 0, 0.5f), wide = play (in, 0, 1); const auto spread = [&] (const Buffer& b) { return dB (look (b, -1) / look (b, 1)); };
        const double loud = dB (rms (wide, 1, 2, fs) / rms (plain, 1, 2, fs));
        check (std::abs (spread (plain)) < 3 && spread (half) > spread (plain) + 0.6 && spread (wide) > spread (half) + 0.6 && std::abs (loud) < 1.2, name + ": sides against middle " + n1 (spread (plain)) + ", " + n1 (spread (half)) + " and " + n1 (spread (wide)) + " dB at Width 0, 50 and 100%, loudness " + n1 (loud));
    }
}

// What Width does to the ears: level of the sides against the middle, how alike left and right are, how alike the two EARS are in front of
// speakers (a round head between them), what's left in mono, and how loud it all is. In three bands.
struct Ears { double sides, alike, ears, mono, loud, level, lean, swing; };
Ears listen (const Buffer& b, double fs, double from, double to, double lowHz, double highHz)
{
    const int a = (int) (from * fs), n = (int) ((to - from) * fs); std::vector<float> x[2], e[2];
    for (int c = 0; c < 2; ++c) { x[c].assign (b.getReadPointer (c) + a, b.getReadPointer (c) + a + n); for (int k = 0; k < 2; ++k) { juce::IIRFilter f, g; f.setCoefficients (juce::IIRCoefficients::makeHighPass (fs, lowHz)); g.setCoefficients (juce::IIRCoefficients::makeLowPass (fs, highHz)); f.processSamples (x[c].data(), n); g.processSamples (x[c].data(), n); } }
    // A sphere of 8.75 cm: the far ear hears later and duller (Brown and Duda, 1998), speakers 30 degrees to either side.
    const auto head = [fs, n] (const std::vector<float>& in, double degrees) { const double w = 2 * 343 / 0.0875, al = 1.05 + 0.95 * std::cos (degrees * 1.2 * juce::MathConstants<double>::pi / 180), t = 2 * fs, b0 = (al * t + w) / (t + w), b1 = (w - al * t) / (t + w), a1 = (w - t) / (t + w); std::vector<float> o ((size_t) n); double was = 0, y = 0; for (int i = 0; i < n; ++i) { const double v = in[(size_t) i]; y = b0 * v + b1 * was - a1 * y; was = v; o[(size_t) i] = (float) y; } return o; };
    const int late = juce::roundToInt (0.000261 * fs);
    for (int c = 0; c < 2; ++c) { const auto near = head (x[c], 60), far = head (x[1 - c], 120); e[c].resize ((size_t) n); for (int i = 0; i < n; ++i) e[c][(size_t) i] = near[(size_t) i] + (i >= late ? far[(size_t) (i - late)] : 0); }
    const auto most = [fs, n] (const std::vector<float>& l, const std::vector<float>& r) { double ll = 1e-20, rr = 1e-20, best = 0; for (int i = 0; i < n; ++i) { ll += l[(size_t) i] * l[(size_t) i]; rr += r[(size_t) i] * r[(size_t) i]; } const int reach = (int) (0.001 * fs); for (int d = -reach; d <= reach; ++d) { double v = 0; for (int i = reach; i < n - reach; ++i) v += l[(size_t) i] * r[(size_t) (i + d)]; best = std::max (best, std::abs (v) / std::sqrt (ll * rr)); } return best; };
    // How far each little piece leans left or right, in third-octave bands over 25 ms: the typical difference between the two sides, in dB.
    const auto swing = [fs, n, lowHz, highHz] (const std::vector<float>* v)
    {
        const int w = (int) (0.025 * fs); double sum = 0; int count = 0;
        for (double hz = lowHz * 1.3; hz < highHz * 0.8; hz *= 1.6) { std::vector<float> y[2] { v[0], v[1] }; for (auto& z : y) for (int k = 0; k < 2; ++k) { juce::IIRFilter f; f.setCoefficients (juce::IIRCoefficients::makeBandPass (fs, hz, 3.5)); f.processSamples (z.data(), n); }
            for (int i = 0; i + w <= n; i += w) { double p = 1e-12, q = 1e-12; for (int j = i; j < i + w; ++j) { p += y[0][(size_t) j] * y[0][(size_t) j]; q += y[1][(size_t) j] * y[1][(size_t) j]; } const double d = 10 * std::log10 (p / q); sum += d * d; ++count; } }
        return std::sqrt (sum / std::max (1, count));
    };
    double m = 0, s = 0, lr = 0, l2 = 1e-20, r2 = 1e-20; for (int i = 0; i < n; ++i) { const double l = x[0][(size_t) i], r = x[1][(size_t) i]; m += (l + r) * (l + r) / 4; s += (l - r) * (l - r) / 4; lr += l * r; l2 += l * l; r2 += r * r; }
    return { 10 * std::log10 (s / m), lr / std::sqrt (l2 * r2), most (e[0], e[1]), 10 * std::log10 (m / n), 10 * std::log10 ((l2 + r2) / 2 / n), 10 * std::log10 (s / n), swing (x), swing (e) };
}

void widths()
{
    title ("What Width does"); const double fs = 48000;
    for (int room = 0; room < 3; ++room) for (bool mono : { true, false }) for (bool start : { false, true })
    {
        if (start && ! mono) continue;
        auto in = start ? click (1.5, fs) : pink (3, fs, 0.25f, 3); if (start) for (int c = 0; c < 2; ++c) for (int i = 0; i < 480; ++i) in.setSample (c, i, 0.5f * (float) std::sin (i * i * 0.0011) * (1 - (float) i / 480)); else if (mono) in.copyFrom (1, 0, in, 0, 0, in.getNumSamples());
        std::cout << "  " << ID::roomNames[room] << (start ? ", one hit, its first 80 ms" : mono ? ", mono in" : ", stereo in") << std::endl; Ears was[4] {};
        for (float width : { 0.0f, 0.5f, 1.0f })
        {
            auto b = in; Rig r; r.only (room); for (auto* z : { ID::duck, ID::presence }) r.put (ID::of (room, z), 0); r.put (ID::of (room, ID::mix), 1); r.put (ID::of (room, ID::size), room == 0 ? 0.6f : room == 1 ? 3.0f : 8.0f); r.put (ID::of (room, ID::width), width); r.prepareToPlay (fs, 256); r.run (b);
            struct Band { const char* name; double low, high; }; const Band bands[] { { "all", 60, 16000 }, { "60-180", 60, 180 }, { "250-1k", 250, 1000 }, { "2-10k", 2000, 10000 } }; std::cout << "    " << juce::String (juce::roundToInt (width * 100)).paddedLeft (' ', 3) << "%";
            for (int i = 0; i < 4; ++i) { const auto v = listen (b, fs, start ? 0 : 1, start ? 0.08 : 3, bands[i].low, bands[i].high); if (width == 0) was[i] = v; std::cout << " | " << bands[i].name << ": S/M " << n1 (v.sides) << " corr " << juce::String (v.alike, 2) << " ears " << juce::String (v.ears, 2) << " lean " << n1 (v.lean) << "/" << n1 (v.swing) << " side " << n1 (v.level - was[i].level) << " mono " << n1 (v.mono - was[i].mono) << " loud " << n1 (v.loud - was[i].loud); }
            std::cout << std::endl;
            if (width == 1 && ! start)
            {
                const auto all = listen (b, fs, 1, 3, 60, 16000), low = listen (b, fs, 1, 3, 60, 180), high = listen (b, fs, 1, 3, 2000, 10000);
                check (all.ears < was[0].ears + 0.02 && low.ears < was[1].ears - 0.15 && high.ears < 0.45 && high.lean > was[3].lean * 1.8, "the two ears hear more different things, in the lows and overall, and the highs lean further out");
                check (all.mono - was[0].mono > -2.6 && std::abs (all.loud - was[0].loud) < 1.2, "it holds up in mono and is as loud");
            }
        }
    }
}

void colours()
{
    title ("Color");
    for (int room = 0; room < 3; ++room)
        for (float seconds : { 0.0f, 1.0f })
        {
            double low[3], high[3], all[3]; const float at[] { 0, 0.5f, 1 };
            for (int i = 0; i < 3; ++i)
            {
                auto b = pink (4, 48000, 0.25f, 2); Rig r; r.only (room); r.put (ID::of (room, ID::color), at[i]); for (auto* z : { ID::duck, ID::presence, ID::move }) r.put (ID::of (room, z), 0); r.put (ID::of (room, ID::mix), 1); r.put (ID::of (room, ID::size), room == 0 ? 0.4f + seconds : 2.0f + 3 * seconds); r.put (ID::sheen, 0); r.prepareToPlay (48000, 256); r.run (b);
                const auto band = [&] (double a, double z) { std::vector<float> x (b.getReadPointer (0) + 48000, b.getReadPointer (0) + 130000); for (int k = 0; k < 2; ++k) { juce::IIRFilter f, g; f.setCoefficients (juce::IIRCoefficients::makeHighPass (48000, a)); g.setCoefficients (juce::IIRCoefficients::makeLowPass (48000, z)); f.processSamples (x.data(), (int) x.size()); g.processSamples (x.data(), (int) x.size()); } double s = 0; for (auto v : x) s += v * v; return dB (std::sqrt (s / (double) x.size())); };
                low[i] = band (80, 250); high[i] = band (4000, 14000); all[i] = dB (rms (b, 1, 2, 48000));
            }
            const auto bright = [&] (int i) { return high[i] - low[i]; };
            check (bright (0) < bright (1) - 2 && bright (1) < bright (2) - 2, juce::String (ID::roomNames[room]) + (seconds > 0 ? " long: " : ": ") + "highs against lows " + n1 (bright (0)) + " dB at Cold, " + n1 (bright (1)) + " in the middle, " + n1 (bright (2)) + " at Warm (loudness " + n1 (all[0]) + ", " + n1 (all[1]) + ", " + n1 (all[2]) + ")");
        }
}

void cuts()
{
    title ("Low Cut and High Cut");
    for (int room = 0; room < 3; ++room)
    {
        const auto play = [&] (float low, float high, bool withDry = false) { auto b = noise (3, 48000, 0.3f, 2.5); Rig r; r.only (room, withDry); for (auto* z : { ID::duck, ID::presence, ID::move }) r.put (ID::of (room, z), 0); r.put (ID::of (room, ID::mix), 0.5f); r.put (ID::sheen, 0); r.put (ID::of (room, ID::lowCut), low); r.put (ID::of (room, ID::highCut), high); r.prepareToPlay (48000, 256); r.run (b); return b; };
        const auto open = play (20, 20000), low = play (400, 20000), high = play (20, 3000), dryOpen = play (20, 20000, true), dryLow = play (400, 20000, true);
        const auto band = [] (const Buffer& b, double hz) { std::vector<float> x (b.getReadPointer (0) + 48000, b.getReadPointer (0) + 120000); for (int k = 0; k < 2; ++k) { juce::IIRFilter f; f.setCoefficients (juce::IIRCoefficients::makeBandPass (48000, hz, 4)); f.processSamples (x.data(), (int) x.size()); } double e = 0; for (auto v : x) e += v * v; return std::sqrt (e); };
        const auto down = [&] (const Buffer& b, double hz) { return dB (band (b, hz) / band (open, hz)); };
        check (std::abs (down (low, 400) + 6) < 1 && down (low, 150) < -14 && down (low, 150) > -22 && down (low, 2000) > -1, juce::String (ID::roomNames[room]) + ": Low Cut at 400 Hz: " + n1 (down (low, 150)) + " dB at 150 Hz, " + n1 (down (low, 400)) + " at 400, " + n1 (down (low, 2000)) + " at 2 kHz");
        check (std::abs (down (high, 3000) + 6) < 1 && down (high, 8000) < -14 && down (high, 8000) > -26 && down (high, 600) > -1, "   High Cut at 3 kHz: " + n1 (down (high, 8000)) + " dB at 8 kHz, " + n1 (down (high, 3000)) + " at 3, " + n1 (down (high, 600)) + " at 600 Hz");
        double worst = 0; for (int i = 4800; i < open.getNumSamples(); ++i) worst = std::max (worst, (double) std::abs ((dryLow.getSample (0, i) - low.getSample (0, i)) - (dryOpen.getSample (0, i) - open.getSample (0, i)))); check (worst < 1e-5, "   and the dry sound isn't cut");
    }
}

void presetsPlay()
{
    title ("Presets");
    for (int room = 0; room < 3; ++room)
    {
        double low = 100, high = -100; juce::StringArray names; bool fine = true;
        for (int i = 0; i < presetCount; ++i)
        {
            auto b = pink (2.5, 48000, 0.25f, 1.8); const double loud = rms (b, 1.0, 1.8, 48000); Rig r; r.only (room); r.choosePreset (room, i); r.put (ID::of (room, ID::duck), 0); r.prepareToPlay (48000, 256); r.run (b);
            const double v = dB (rms (b, 1.0, 1.8, 48000) / loud); low = std::min (low, v); high = std::max (high, v); std::cout << "        " << presets[room][(size_t) i].name << " " << n1 (v) << std::endl; fine = fine && clean (b, 3); names.addIfNotAlreadyThere (presets[room][(size_t) i].name);
        }
        check (fine && names.size() == presetCount, juce::String (ID::roomNames[room]) + ": " + juce::String (names.size()) + " names, all play cleanly");
        check (high - low < 9 && high < -2 && low > -22, "   next to the dry sound they sit between " + n1 (low) + " and " + n1 (high) + " dB");
    }
    Rig r; r.choosePreset (1, 4); r.choosePreset (0, 6); r.put ("shadeSize", 1.23f); const float before = r.value ("shadeSize"); r.choosePreset (0, 2); r.choosePreset (2, 3);
    check (juce::exactlyEqual (before, r.value ("shadeSize")) && r.presetOf (1) == 4 && r.presetIsChanged (1) && ! r.presetIsChanged (0), "picking one leaves the other two reverbs alone");
}

void ducking()
{
    title ("Duck");
    const double fs = 48000;
    const auto play = [&] (int room, float duck, bool hits)
    {
        // Either a steady sound or a drum hit every half second.
        auto b = noise (4, fs, 0.5f, 2.5); if (hits) for (int i = 0; i < b.getNumSamples(); ++i) if (std::fmod (i / fs, 0.5) > 0.08) for (int c = 0; c < 2; ++c) b.setSample (c, i, 0);
        Rig r (fs);
        r.only (room).with (ID::duckDry, 1).with (ID::duckReverbs, 0);
        r.put (ID::of (room, ID::duck), duck); r.put (ID::of (room, ID::presence), 0); r.put (ID::of (room, ID::size), room == 0 ? 1.2f : 4.0f); r.prepareToPlay (fs, 256); r.run (b);
        return b;
    };
    for (int room = 0; room < 3; ++room)
    {
        const juce::String name (ID::roomNames[room]); const auto open = play (room, 0, false), down = play (room, 1, false), openHits = play (room, 0, true), downHits = play (room, 1, true);
        const auto gap = [&] (const Buffer& a, const Buffer& b, double from, double to) { return dB (rms (b, from, to, fs)) - dB (rms (a, from, to, fs)); };
        const double held = gap (open, down, 1, 2.4), after = gap (open, down, 2.6, 2.7), hit = gap (openHits, downHits, 1.515, 1.57), between = gap (openHits, downHits, 1.68, 1.95);
        check (hit < -14 && between > -1.5, name + " at 100%: " + n1 (hit) + " dB on a drum hit, " + n1 (between) + " a tenth of a second after it");
        check (held < -4 && held > -11 && after > -1.5, "   " + n1 (held) + " dB under a sound that never stops, so it's still heard, " + n1 (after) + " after it");
    }
    // Sheen can wait for the other reverbs: they keep it down after the dry has stopped.
    Rig quiet; quiet.only (2).with (ID::duckDry, 0).with (ID::duckReverbs, 1).with ("sheenDuck", 1); auto alone = noise (2, fs, 0.5f, 1.0); quiet.prepareToPlay (fs, 256); quiet.run (alone);
    Rig busy; busy.only (2).with (ID::duckDry, 0).with (ID::duckReverbs, 1).with ("sheenDuck", 1).with ("shadeOn", 1).with ("shadeMix", 0.6f).with ("shadeDuck", 0).with ("shadeSize", 4); busy.prepareToPlay (fs, 256); auto both = noise (2, fs, 0.5f, 1.0); float held = 0; busy.run (both, [&] (double t) { if (t > 1.05 && t < 1.8) held = std::max (held, busy.engine.ducked[2].load()); });
    check (held > 0.2f && quiet.engine.ducked[2] < 0.01f, "Sheen on Reverbs ducks under Shade's tail, and not when it's alone");
}

void presence()
{
    title ("Presence");
    for (int room = 0; room < 3; ++room)
    {
        const auto with = [room] (float p) { auto b = noise (3, 48000, 0.25f, 2); Rig r; r.only (room); r.put (ID::of (room, ID::presence), p); r.put (ID::of (room, ID::duck), 0); r.put (ID::of (room, ID::mix), 1); r.prepareToPlay (48000, 256); r.run (b); return b; };
        const auto off = with (0), full = with (1); const double d = dB (rms (full, 1, 2, 48000) / rms (off, 1, 2, 48000));
        const auto band = [] (const Buffer& b, double hz) { std::vector<float> x (b.getReadPointer (0) + 48000, b.getReadPointer (0) + 96000); for (int k = 0; k < 2; ++k) { juce::IIRFilter f; f.setCoefficients (juce::IIRCoefficients::makeBandPass (48000, hz, 1.4)); f.processSamples (x.data(), (int) x.size()); } double s = 0; for (auto v : x) s += v * v; return std::sqrt (s / x.size()); };
        const auto change = [&] (double hz) { return dB (band (full, hz) / band (off, hz)); };
        check (std::abs (d) < 2.6, juce::String (ID::roomNames[room]) + ": loudness changes by " + n1 (d) + " dB");
        check (change (3200) - change (400) > 4, "   3.2 kHz " + n1 (change (3200)) + ", 400 Hz " + n1 (change (400)) + ", 12 kHz " + n1 (change (12000)) + " dB");
    }
}

void droning()
{
    title ("Sheen and Drone");
    const double fs = 48000; auto chord = silence (30, fs); for (int i = 0; i < 2 * 48000; ++i) for (int c = 0; c < 2; ++c) chord.setSample (c, i, 0.15f * (float) (std::sin (i * 220 * 6.28318 / fs) + std::sin (i * 277.2 * 6.28318 / fs) + std::sin (i * 329.6 * 6.28318 / fs)));
    { Rig r; r.only (2).with ("sheenSize", 3).with ("sheenDuck", 0).with ("sheenAmount", 0.4f); r.prepareToPlay (fs, 256); r.run (chord, [&] (double t) { r.put (ID::drone, t > 1.8 && t < 22 ? 1.0f : 0.0f); }); }
    const double early = dB (rms (chord, 3, 6, fs)), late = dB (rms (chord, 18, 22, fs)), after = dB (rms (chord, 27, 28, fs));
    check (std::abs (late - early) < 2.5 && early > -50, "Drone holds: " + n1 (early) + " dB at 3 s, " + n1 (late) + " at 20 s");
    check (after < late - 40, "and lets go when it's clicked off: " + n1 (after) + " dB 5 s later");
    auto b = noise (50, fs, 0.9f, 45); Rig r; r.only (2).with ("sheenSize", 30).with ("sheenAmount", 1).with ("sheenDuck", 0).with ("sheenMix", 0.5f).with ("sheenColor", 1); r.prepareToPlay (fs, 256); r.run (b);
    check (clean (b, 6) && rms (b, 38, 45, fs) < 1.3 * rms (b, 23, 30, fs), "full Sheen, 30 s long, 45 seconds of loud noise: settles, never runs away (peak " + n1 (dB (b.getMagnitude (0, b.getNumSamples()))) + " dB)");
}

void hosts()
{
    title ("Hosts");
    for (const double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        for (const int size : { 32, 1024 })
        {
            auto b = noise (0.7, fs, 0.5f, 0.4); Rig r (fs, size); r.only (0, true).with ("shadeOn", 1).with ("sheenOn", 1); const auto t = juce::Time::getMillisecondCounterHiRes(); r.run (b); const double load = (juce::Time::getMillisecondCounterHiRes() - t) / 7;
            check (clean (b, 4) && load < 60, "all three, " + n1 (fs / 1000) + " kHz, blocks of " + juce::String (size) + ": " + n1 (load) + "% of one core");
        }
    using Set = juce::AudioChannelSet; const auto fits = [] (Set in, Set out) { Rig r; ShReverbProcessor::BusesLayout l; l.inputBuses.add (in); l.outputBuses.add (out); return r.setBusesLayout (l); };
    check (fits (Set::mono(), Set::mono()) && fits (Set::mono(), Set::stereo()) && fits (Set::stereo(), Set::stereo()), "mono, mono to stereo and stereo");
    check (! fits (Set::stereo(), Set::mono()) && ! fits (Set::create5point1(), Set::create5point1()), "and no others");
    { Rig r; check (r.getBusCount (true) == 1 && r.getTotalNumInputChannels() == 2, "no sidechain input, so no host shows a menu for one"); }
    for (const bool wide : { false, true })
        {
            Rig r; ShReverbProcessor::BusesLayout l; l.inputBuses.add (Set::mono()); l.outputBuses.add (wide ? Set::stereo() : Set::mono()); r.setBusesLayout (l); r.only (0, true).with ("shadowDuck", 1).with ("shadowMix", 1); r.prepareToPlay (48000, 256);
            Buffer b (juce::jmax (r.getTotalNumInputChannels(), r.getTotalNumOutputChannels()), 48000); b.clear(); b.setSample (0, 100, 0.8f); r.run (b);
            const double tail = rms (b, 0.05, 0.45, 48000), later = b.getMagnitude (b.getNumChannels() - 1, 40000, 8000);
            check (tail > 1e-4 && later < 0.05, juce::String ("mono to ") + (wide ? "stereo" : "mono") + ": there's a tail");
        }
    { Rig r (48000, 64); r.only (0, true); auto b = noise (0.5, 48000, 0.5f); juce::MidiBuffer m; r.processBlock (b, m); Buffer none (2, 0); r.processBlock (none, m); check (clean (b), "a block far bigger than promised, and an empty one"); }
    {
        Rig a; a.choosePreset (0, 3); a.choosePreset (2, 5); a.put ("sheenMix", 0.77f); a.put (ID::dry, 0); a.put (ID::drone, 1); a.tab = 2; juce::MemoryBlock data; a.getStateInformation (data); ShReverbProcessor b; b.setStateInformation (data.getData(), (int) data.getSize());
        bool all = true; for (auto* p : a.getParameters()) { auto* q = b.getParameters()[p->getParameterIndex()]; const bool drone = p == a.apvts.getParameter (ID::drone); all = all && std::abs (q->getValue() - (drone ? 0.0f : p->getValue())) < 1e-5f; }
        check (all && b.tab == 2 && b.presetOf (0) == 3 && b.presetOf (2) == 5, "a saved song opens the same, on the same tab, with Drone let go"); b.setStateInformation ("junk", 4);
    }
    {
        // Every knob turned while a low note plays. Anything sudden in it would be a click.
        const double fs = 48000; double worst = 0; juce::String which;
        for (int room = 0; room < 3; ++room)
            for (const char* what : { "Size", "Color", "Duck", "Move", "Presence", "Mix", "On", "Delay", "Width", "LowCut", "HighCut" })
            {
                const auto play = [&] (bool turn) { auto b = silence (3, fs); for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.3f * std::sin ((float) i * 110 * 6.28318f / 48000)); Rig r; r.only (room); r.put (ID::of (room, ID::mix), 0.6f); r.prepareToPlay (fs, 256); auto* p = r.apvts.getParameter (ID::of (room, what)); const float start = p->getValue();
                                                    r.run (b, [&] (double t) { if (turn && t > 1.5) p->setValueNotifyingHost (juce::String (what) == "On" ? (std::fmod (t, 0.5) < 0.25 ? 0.0f : 1.0f) : juce::jlimit (0.0f, 1.0f, start + 0.4f * (float) std::sin ((t - 1.5) * 9))); }); return b; };
                const auto sharp = [] (const Buffer& b) { std::vector<float> x (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples()); for (int k = 0; k < 3; ++k) { juce::IIRFilter f; f.setCoefficients (juce::IIRCoefficients::makeHighPass (48000, 5000)); f.processSamples (x.data(), (int) x.size()); } float m = 0; for (size_t i = 72000; i < x.size(); ++i) m = std::max (m, std::abs (x[i])); return (double) m; };
                const double v = sharp (play (true)); if (v > worst) { worst = v; which = juce::String (ID::roomNames[room]) + " " + what; }
            }
        check (worst < 0.004, "no clicks while knobs turn (worst: " + which + ", " + n1 (dB (worst)) + " dB above 5 kHz)");
    }
    { Rig r; r.only (0, true).with ("shadeOn", 1).with ("sheenOn", 1); auto b = noise (0.2, 48000, 0.5f); r.run (b); r.reset(); auto after = silence (1, 48000); r.run (after); check (juce::exactlyEqual (after.getMagnitude (0, after.getNumSamples()), 0.0f), "nothing is left over after the host resets it"); }
}

// The picture is still, and only the vertical dials and the on dots change it.
void still()
{
    title ("The picture keeps still");
    ShReverbProcessor p; p.prepareToPlay (48000, 512); ShReverbEditor e (p); for (int t = 0; t < 3; ++t) p.choosePreset (t, 0);
    auto loud = noise (0.2, 48000, 0.5f); juce::MidiBuffer m;
    const auto play = [&] { int moved = 0; for (int i = 0; i < 60; ++i) { juce::AudioBuffer<float> b (p.getTotalNumInputChannels(), 512); b.clear(); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, loud, c, (i % 10) * 512, 512); p.processBlock (b, m); const auto was = e.scene; e.step(); moved += ! (was == e.scene); } return moved; };
    for (int t = 0; t < 3; ++t)
    {
        const juce::String room (ID::roomNames[t]); p.put (ID::of (t, ID::on), 1); e.show (t); e.step(); const auto was = e.scene;
        for (auto* what : { ID::size, ID::move, ID::duck, ID::presence, ID::color, ID::delay }) p.put (ID::of (t, what), 1);
        if (t == 2) p.put (ID::drone, 1);
        e.step(); check (e.scene == was && play() == 0, room + ": nothing moves while it plays, with Size, Delay, Color, Duck, Move and Presence all the way up");
        p.put (ID::of (t, ID::mix), 1); p.put (ID::of (t, ID::width), 1); e.step(); check (! (e.scene == was) && play() == 0, "   Mix and Width move their own dials");
        // Moving a dial only redraws what changed. It has to come out the same as drawing everything.
        bool alike = true; Light moving; auto scene = e.scene; juce::Random dice (4); moving.render (scene, 0.6f);
        for (int n = 0; n < 60; ++n)
        {
            auto& dial = scene.dial[dice.nextInt (Plan::dials (t))]; dial = n % 3 == 0 ? dice.nextFloat() : juce::jlimit (0.0f, 1.0f, dial + 0.1f * (dice.nextFloat() - 0.5f)); Light whole; if (n % 4 == 1) scene.rise[dice.nextInt (3)] = n % 8 == 1 ? dice.nextFloat() : (float) dice.nextInt (2); auto soft = moving.render (scene, 0.6f).createCopy(); { const juce::Image::BitmapData to (soft, juce::Image::BitmapData::readWrite); for (auto& on : moving.layers) if (! on.area.isEmpty()) { const juce::Image::BitmapData from (on.image, juce::Image::BitmapData::readOnly); for (int y = 0; y < from.height; ++y) std::memcpy (to.getPixelPointer (on.area.getX(), on.area.getY() + y), from.getLinePointer (y), (size_t) (from.width * from.pixelStride)); } }
            const juce::Image::BitmapData a (soft, juce::Image::BitmapData::readOnly), b (whole.render (scene, 0.6f), juce::Image::BitmapData::readOnly);
            for (int y = 0; y < a.height; ++y) for (int x = 0; x < a.width; ++x) { alike = alike && std::memcmp (a.getPixelPointer (x, y), b.getPixelPointer (x, y), 4) == 0; }
        }
        check (alike, "   and the picture is the same as one drawn from scratch");
        for (auto* c : e.getChildComponent (0)->getChildren()) if (auto* knob = dynamic_cast<Knob*> (c); knob != nullptr && knob->isVisible() && knob->getName() == "Color") check (knob->valueToProportionOfLength (0) < 0.001 && knob->getTextFromValue (0).startsWith ("Cold") && knob->getTextFromValue (1).startsWith ("Warm") && std::abs (knob->getValueFromText ("Cold 40%") - 0.3) < 0.001, "   Color: cold on the left, warm on the right");
    }
}

// Another tab is there at once: its picture was made while nobody needed the time, and its knobs never stand on the old one.
void switching()
{
    title ("Switching tabs");
    const auto alike = [] (Light& one, const Scene& scene, float scale)
    {
        const auto flat = [&] (Light& l) { auto im = l.render (scene, scale).createCopy(); const juce::Image::BitmapData to (im, juce::Image::BitmapData::readWrite); for (auto& on : l.layers) if (! on.area.isEmpty()) { const juce::Image::BitmapData from (on.image, juce::Image::BitmapData::readOnly); for (int y = 0; y < from.height; ++y) std::memcpy (to.getPixelPointer (on.area.getX(), on.area.getY() + y), from.getLinePointer (y), (size_t) (from.width * from.pixelStride)); } return im; };
        Light fresh; const auto x = flat (one), y = flat (fresh); const juce::Image::BitmapData a (x, juce::Image::BitmapData::readOnly), b (y, juce::Image::BitmapData::readOnly);
        bool ok = a.width == b.width && a.height == b.height; for (int r = 0; ok && r < a.height; ++r) ok = std::memcmp (a.getLinePointer (r), b.getLinePointer (r), (size_t) (a.width * a.pixelStride)) == 0; return ok;
    };
    // Every way of getting there has to end in the picture that is drawn from scratch: ready, half ready, changed on the way, another size.
    Light light; juce::Random dice (7); int same = 0; const int tries = 60; float scale = 0.6f; Scene scene; light.render (scene, scale);
    for (int n = 0; n < tries; ++n)
    {
        if (n % 9 == 8) { scale = 0.4f + 0.3f * dice.nextFloat(); light.render (scene, scale); }
        for (int steps = dice.nextInt (40); --steps >= 0;) { Scene other; other.tab = (scene.tab + 1 + dice.nextInt (2)) % 3; other.solid = dice.nextInt (8) == 0 ? 0.0f : 0.68f; for (float& d : other.dial) d = dice.nextFloat(); light.ahead (other, scale, 0.5); }
        scene.tab = dice.nextInt (3); scene.solid = dice.nextInt (4) == 0 ? 0.0f : 0.68f; for (float& d : scene.dial) d = dice.nextFloat(); for (float& r : scene.rise) r = dice.nextInt (3) == 0 ? dice.nextFloat() : (float) dice.nextInt (2);
        same += alike (light, scene, scale);
    }
    check (same == tries, juce::String (same) + " of " + juce::String (tries) + " switches end in the picture drawn from scratch");

    ShReverbProcessor p; p.prepareToPlay (48000, 512); ShReverbEditor e (p); const auto draw = [&] { juce::Image im (juce::Image::ARGB, e.getWidth() * 2, e.getHeight() * 2, true, juce::SoftwareImageType()); juce::Graphics g (im); g.addTransform (juce::AffineTransform::scale (2)); e.paintEntireComponent (g, true); };
    draw(); int turns = 0; double longest = 0; for (bool ready = false; ! ready && turns < 5000; ++turns) { const double from = juce::Time::getMillisecondCounterHiRes(); ready = e.prepare (8); longest = std::max (longest, juce::Time::getMillisecondCounterHiRes() - from); }
    const float at = e.light.scaleNow(); check (turns < 5000 && e.light.isReady (0, at) && e.light.isReady (2, at), "the other two are made in " + juce::String (turns) + " short turns, the longest " + n1 (longest) + " ms");
    bool together = true; double worst = 0; for (int t : { 2, 1, 0, 2, 0, 1, 2 }) { e.pick (t); together = together && e.scene.tab == t && e.light.isReady (t, at); for (auto* c : e.getChildComponent (0)->getChildren()) if (auto* knob = dynamic_cast<Knob*> (c); knob != nullptr && knob->isVisible() && knob->getName() == "Sheen") together = together && t == 2; const double from = juce::Time::getMillisecondCounterHiRes(); e.light.render (e.scene, at); worst = std::max (worst, juce::Time::getMillisecondCounterHiRes() - from); draw(); }
    check (together, "a tab's knobs and the picture behind them change together"); check (worst < 40, "a picture that's ready takes at most " + n1 (worst) + " ms");
}

void opening()
{
    title ("Opening");
    ShReverbProcessor made; const auto isOn = [] (ShReverbProcessor& p, int t) { return p.value (ID::of (t, ID::on)) > 0.5f; };
    check (made.tab == 1 && ! isOn (made, 0) && isOn (made, 1) && ! isOn (made, 2), "a new one opens on Shade, with only Shade on");
    const auto is = [&] (const char* id, float v) { return std::abs (made.value (id) - v) < 0.001f; }; bool plain = is ("shadeSize", 3) && is ("shadeMix", 0.4f) && is ("shadowMix", 0.4f) && is ("sheenMix", 0.4f) && is (ID::sheen, 0.4f) && is (ID::drone, 0) && is (ID::dry, 1);
    for (int t = 0; t < 3; ++t) plain = plain && is (ID::of (t, ID::color).toRawUTF8(), 0.5f) && is (ID::of (t, ID::duck).toRawUTF8(), 0) && is (ID::of (t, ID::move).toRawUTF8(), 0) && is (ID::of (t, ID::presence).toRawUTF8(), 0) && is (ID::of (t, ID::delay).toRawUTF8(), 0) && is (ID::of (t, ID::width).toRawUTF8(), 0) && ! made.presetIsChanged (t);
    check (plain, "Shade at 3 seconds, every Mix and the Sheen dial at 40%, the rest at 0, Color in the middle");
    juce::MemoryBlock song; made.getStateInformation (song); const auto saved = juce::AudioProcessor::getXmlFromBinary (song.getData(), (int) song.getSize()); int kept = 0; for (auto* one : saved->getChildIterator()) kept += one->hasAttribute ("value");
    check (kept == made.getParameters().size(), "a song keeps every setting, also the untouched ones");
    { ShReverbProcessor was, now; for (auto* id : { "shadowMix", "sheenMix", ID::sheen }) was.put (id, 0); juce::MemoryBlock data; was.getStateInformation (data); now.setStateInformation (data.getData(), (int) data.getSize()); check (now.value ("shadowMix") == 0 && now.value ("sheenMix") == 0 && now.value (ID::sheen) == 0 && std::abs (now.value ("shadeMix") - 0.4f) < 0.001f, "a song from 1.4 keeps the zeros it opened with"); }
    // What 1.0 saved for a new one: on Shadow, with only Shadow on.
    int gone = 0; made.tab = 0; made.put ("shadowOn", 1); made.put ("shadeOn", 0); made.getStateInformation (song);
    { auto xml = juce::AudioProcessor::getXmlFromBinary (song.getData(), (int) song.getSize()); xml->setAttribute ("side", true); for (int i = xml->getNumChildElements(); --i >= 0;) if (auto* one = xml->getChildElement (i); one->getStringAttribute ("id").endsWith ("Delay") || one->getStringAttribute ("id").endsWith ("Width")) { xml->removeChildElement (one, true); ++gone; } song.reset(); juce::AudioProcessor::copyXmlToBinary (*xml, song); }     // it had a sidechain too
    check (gone == 6, "(a song from before Delay and Width)"); ShReverbProcessor old; old.setStateInformation (song.getData(), (int) song.getSize());
    check (old.tab == 0 && isOn (old, 0) && ! isOn (old, 1) && old.value ("shadowWidth") < 0.001f && old.value ("shadowDelay") < 0.001f, "a song from before keeps its own tab and reverbs");
}

// Several copies at once: windows opened and closed over and over while they play, and a song that opens with the window showing.
void windows()
{
    title ("Opening and closing the window");
    constexpr int copies = 4; juce::MemoryBlock song; std::unique_ptr<ShReverbProcessor> p[copies]; std::unique_ptr<juce::AudioProcessorEditor> w[copies]; std::vector<std::thread> players; std::atomic<bool> stop { false }, bad { false }; juce::Random r (5); int opened = 0;
    const auto look = [] (juce::AudioProcessorEditor& e) { juce::Image im (juce::Image::ARGB, e.getWidth(), e.getHeight(), true, juce::SoftwareImageType()); juce::Graphics g (im); e.paintEntireComponent (g, true); };
    for (auto& one : p) { one = std::make_unique<ShReverbProcessor>(); one->prepareToPlay (48000, 256); }
    for (auto& one : p) players.emplace_back ([&stop, &bad, q = one.get()] { juce::Random n; juce::MidiBuffer m; juce::AudioBuffer<float> b (q->getTotalNumInputChannels(), 256); while (! stop) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, n.nextFloat() - 0.5f); q->processBlock (b, m); if (! std::isfinite (b.getSample (0, 255))) bad = true; juce::Thread::sleep (1); } });
    for (int i = 0; i < 300; ++i)
    {
        const int c = r.nextInt (copies); auto& q = *p[c]; if (w[c] != nullptr) w[c].reset(); else { w[c].reset (q.createEditor()); ++opened; if (r.nextBool()) w[c]->setSize (750 + r.nextInt (400), 470); look (*w[c]); }
        q.choosePreset (r.nextInt (3), r.nextInt (13)); q.tab = r.nextInt (3); if (i % 7 == 0) q.getStateInformation (song); if (i % 11 == 10) q.setStateInformation (song.getData(), (int) song.getSize());
        for (auto& e : w) if (e != nullptr) { dynamic_cast<ShReverbEditor&> (*e).step(); if (r.nextInt (4) == 0) look (*e); }
    }
    for (auto& e : w) e.reset();
    stop = true; for (auto& t : players) t.join(); check (! bad, juce::String (opened) + " windows opened over " + juce::String (copies) + " playing copies, and still here");
    for (int i = 0; i < 20; ++i) { ShReverbProcessor q; std::unique_ptr<juce::AudioProcessorEditor> e; if (i % 2) e.reset (q.createEditor()); q.setStateInformation (song.getData(), (int) song.getSize()); if (e == nullptr) e.reset (q.createEditor()); look (*e); q.prepareToPlay (44100, 512); dynamic_cast<ShReverbEditor&> (*e).step(); look (*e); }
    check (true, "20 songs opened with the window showing");
}

// How much of one core each tab takes, and that one that's off takes next to nothing.
void load()
{
    title ("Load");
    const auto sound = noise (1, 48000, 0.3f);
    const auto cost = [&] (const char* name, std::vector<int> on, bool wasOn) { ShReverbProcessor p; p.prepareToPlay (48000, 128); for (int t = 0; t < 3; ++t) { p.choosePreset (t, 0); p.put (ID::of (t, ID::on), wasOn ? 1.0f : 0.0f); } juce::MidiBuffer m; juce::AudioBuffer<float> b (p.getTotalNumInputChannels(), 128);
        const auto run = [&] (double seconds, bool quiet) { const auto start = juce::Time::getMillisecondCounterHiRes(); for (int i = 0; i < (int) (seconds * 375); ++i) { b.clear(); if (! quiet) for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, sound, c, (i % 375) * 128, 128); p.processBlock (b, m); } return (juce::Time::getMillisecondCounterHiRes() - start) / seconds / 10; };
        run (1, false); for (int t = 0; t < 3; ++t) p.put (ID::of (t, ID::on), 0); for (int t : on) p.put (ID::of (t, ID::on), 1); run (3, false); const double v = run (10, false); std::cout << "     " << name << ": " << n1 (v) << " % of one core" << std::endl; return v; };
    cost ("Shadow alone", { 0 }, false); cost ("Shade alone", { 1 }, false); cost ("Sheen alone", { 2 }, false); const double all = cost ("all three", { 0, 1, 2 }, false), off = cost ("all three turned off again", {}, true); check (off < all / 15, "a tab that's off takes next to nothing");
}

// How smooth the window is while something is turned: a real window on the screen, turned 120 times a second for a while.
void turning()
{
    title ("Turning");
    {
        // From the click to the whole new tab on the screen, in a real window.
        ShReverbProcessor p; p.prepareToPlay (48000, 512); ShReverbEditor e (p); e.addToDesktop (0); e.setVisible (true); auto* messages = juce::MessageManager::getInstance(); const auto clicked = [&] (int t) { const double from = juce::Time::getMillisecondCounterHiRes(); const int was = e.seen.paints; e.pick (t); while (e.seen.paints == was && juce::Time::getMillisecondCounterHiRes() - from < 2000) messages->runDispatchLoopUntil (1); return juce::Time::getMillisecondCounterHiRes() - from; };
        messages->runDispatchLoopUntil (30); std::cout << "     right after opening, Sheen after " << n1 (clicked (2)) << " ms" << std::endl; const double from = juce::Time::getMillisecondCounterHiRes(); while (! e.prepare (0.01) && juce::Time::getMillisecondCounterHiRes() - from < 9000) messages->runDispatchLoopUntil (5); std::cout << "     everything ready after " << n1 (juce::Time::getMillisecondCounterHiRes() - from) << " ms" << std::endl;
        double worst = 0; for (int t : { 1, 2, 1, 0, 1, 2, 0, 2 }) { const double took = clicked (t); worst = std::max (worst, took); std::cout << "     " << ID::roomNames[t] << " after " << n1 (took) << " ms" << std::endl; messages->runDispatchLoopUntil (60); } check (worst < 120, "every tab is there at once");
    }
    auto* loop = juce::MessageManager::getInstance(); const auto now = [] { return juce::Time::getMillisecondCounterHiRes(); };
    for (int width : { ShReverbEditor::usual, 1700 })
        for (int t = 0; t < 3; ++t)
            for (const char* what : { "Size", "Mix", "Move" })
            {
                ShReverbProcessor p; p.prepareToPlay (48000, 512); p.choosePreset (t, 0); p.put (ID::of (t, ID::on), 1); p.tab = t; ShReverbEditor e (p); e.setSize (width, width * Plan::high / Plan::wide); e.addToDesktop (0); e.setVisible (true); loop->runDispatchLoopUntil (300);
                auto* turned = p.apvts.getParameter (ID::of (t, what)); e.seen = {}; const double start = now(); double last = start, longest = 0; int rounds = 0;
                while (now() - start < 1500) { turned->setValueNotifyingHost (0.5f + 0.45f * (float) std::sin ((now() - start) * 0.003)); loop->runDispatchLoopUntil (1); const double at = now(); longest = std::max (longest, at - last); last = at; ++rounds; }
                check ((juce::String (what) == "Mix" ? e.seen.pictures > e.seen.paints * 0.8 : e.seen.pictures == 0) && e.seen.paints > 20, "the knob keeps moving, over a picture that stands still"); std::cout << "     " << ID::roomNames[t] << " " << what << ", " << width << " wide: " << n1 (rounds / 1.5) << " turns, " << n1 (e.seen.pictures / 1.5) << " pictures and " << n1 (e.seen.paints / 1.5) << " paints a second, " << n1 (e.seen.work / std::max (1, e.seen.paints)) << " ms each, busy " << n1 (e.seen.work / 15) << "%, longest wait " << n1 (longest) << " ms, screen scale " << (e.getPeer() != nullptr ? e.getPeer()->getPlatformScaleFactor() : 0) << std::endl;
            }
    for (int width : { ShReverbEditor::usual, 1700 }) for (int t = 0; t < 3; ++t)
    {
        // The secret scene in a real window, at its real speed.
        Secret::forgetForTests(); ShReverbProcessor p; p.prepareToPlay (48000, 512); p.choosePreset (t, 0); p.tab = t; ShReverbEditor e (p); e.setSize (width, width * Plan::high / Plan::wide); e.addToDesktop (0); e.setVisible (true); loop->runDispatchLoopUntil (300);
        for (int i = 0; i < 3; ++i) { p.put (ID::of (i, ID::size), 100); p.put (ID::of (i, ID::mix), 1); } const double from = now(); while (! e.isRevealing() && now() - from < 2000) loop->runDispatchLoopUntil (1);
        e.seen = {}; const double start = now(); while (e.isRevealing() && now() - start < 6000) loop->runDispatchLoopUntil (5); const double took = (now() - start) / 1000;
        check (took > 3.7 && took < 4.4, "the secret scene takes four seconds"); std::cout << "     " << ID::roomNames[t] << " secret, " << width << " wide: " << n1 (e.seen.pictures / took) << " pictures and " << n1 (e.seen.paints / took) << " paints a second, " << n1 (e.seen.work / std::max (1, e.seen.paints)) << " ms each, busy " << n1 (e.seen.work / took / 10) << "%" << std::endl; Secret::setFound();
    }
}

void pictures (const juce::File& folder, bool inLog)
{
    title ("The window");
    folder.createDirectory();
    // Drawn the way the system draws it. With transparency, since a Mac can't draw into 24-bit pictures, which is what a snapshot of an opaque window is.
    const auto snapshot = [] (ShReverbEditor& e, float scale) { juce::Image im (juce::Image::ARGB, juce::roundToInt ((float) e.getWidth() * scale), juce::roundToInt ((float) e.getHeight() * scale), true, juce::NativeImageType()); { juce::Graphics g (im); g.addTransform (juce::AffineTransform::scale (scale)); e.paintEntireComponent (g, true); } return im; };
    const auto save = [&] (ShReverbEditor& e, const juce::String& name, float scale = 1.3333f) { e.step(); auto f = folder.getChildFile (name + ".png"); f.deleteFile(); juce::FileOutputStream s (f); juce::PNGImageFormat().writeImageToStream (snapshot (e, scale), s); };
    for (int t = 0; t < 3; ++t)
    {
        ShReverbProcessor p; p.prepareToPlay (48000, 512); ShReverbEditor e (p); p.choosePreset (t, 0); e.show (t); save (e, juce::String (ID::roomNames[t])); p.put (ID::of (t, ID::lowCut), 250); p.put (ID::of (t, ID::highCut), 8000); save (e, juce::String (ID::roomNames[t]) + " cut"); p.put (ID::of (t, ID::lowCut), 20); p.put (ID::of (t, ID::highCut), 20000);
        {
            // What reaches the screen has to be what was drawn: compared in a grid over the whole window, away from the words.
            const auto shown = snapshot (e, 1.3333f), drawn = juce::SoftwareImageType().convert (e.light.render (e.scene, (float) shown.getWidth() / Plan::wide));
            const auto show = [] (const juce::Image& i, const char* name) { juce::MemoryOutputStream m; juce::JPEGImageFormat j; j.setQuality (0.6f); const auto soft = juce::SoftwareImageType().convert (i); juce::Image small (juce::Image::RGB, 500, 313, true, juce::SoftwareImageType()); { juce::Graphics g (small); g.drawImage (soft, small.getBounds().toFloat()); } j.writeImageToStream (small, m); std::cout << "PICTURE " << name << " " << juce::Base64::toBase64 (m.getData(), m.getDataSize()) << std::endl; };
            if (inLog) { show (shown, "shown"); show (drawn, "drawn"); }
            int same = 0, all = 0; float least = 1, most = 0; for (int y = 160; y < shown.getHeight(); y += 40) for (int x = 20; x < shown.getWidth(); x += 40) { const auto a = shown.getPixelAt (x, y), b = drawn.getPixelAt (x, y); ++all; same += std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue()) < 40; least = std::min (least, a.getBrightness()); most = std::max (most, a.getBrightness()); }
            check (same > all * 9 / 10 && most - least > 0.15f, juce::String (ID::roomNames[t]) + ": the window shows the picture (" + juce::String (same) + " of " + juce::String (all) + " places, brightness " + juce::String (least, 2) + " to " + juce::String (most, 2) + ")");
        }
        double sum = 0; for (int i = 0; i < 20; ++i) { e.scene.solid *= 0.99f; e.light.render (e.scene, 1.5f); sum += e.light.lastWork; } std::cout << "     " << ID::roomNames[t] << ": a new picture takes " << n1 (sum / 20) << " ms at a sharp screen's size" << std::endl;
    }
    ShReverbProcessor p; p.prepareToPlay (48000, 512); ShReverbEditor e (p);
    e.show (0); save (e, "Shadow off"); p.put ("shadowOn", 1); p.put ("shadowSize", 0.1f); p.put ("shadowColor", 0); save (e, "Shadow shortest, warm"); p.put ("shadowSize", 1.8f); p.put ("shadowColor", 1); save (e, "Shadow longest, cold");
    p.choosePreset (1, 0); e.show (1); p.put ("shadeSize", 15); p.put ("shadeMix", 1); save (e, "Shade longest"); p.choosePreset (2, 12); e.show (2); p.put (ID::drone, 1); save (e, "Sheen drone");
    p.put ("sheenSize", 30); p.put ("sheenColor", 0); e.setSize (ShReverbEditor::narrowest, ShReverbEditor::narrowest * 940 / 1500); save (e, "Sheen smallest", 2);
}

// The secret scene, picture by picture: the last Mix goes up, then what was hidden comes out of the surface over four seconds.
void film (const juce::File& folder)
{
    folder.createDirectory(); const auto ease = [] (float a, float b, float x) { const float t = juce::jlimit (0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3 - 2 * t); };
    const auto save = [&] (ShReverbEditor& e, const juce::String& name, float scale, juce::Point<float> mouse, float seen, bool png)
    {
        e.step(); juce::Image im (juce::Image::ARGB, juce::roundToInt ((float) e.getWidth() * scale), juce::roundToInt ((float) e.getHeight() * scale), true, juce::SoftwareImageType());
        { juce::Graphics g (im); g.addTransform (juce::AffineTransform::scale (scale)); e.paintEntireComponent (g, true);
          if (seen > 0) { juce::Path p; for (auto q : { juce::Point<float> { 0, 0 }, { 0, 17 }, { 4, 13.2f }, { 6.8f, 19.4f }, { 9.6f, 18.2f }, { 6.9f, 12.2f }, { 12.2f, 12.2f } }) if (p.isEmpty()) p.startNewSubPath (q); else p.lineTo (q); p.closeSubPath(); p.applyTransform (juce::AffineTransform::scale (1.25f).translated (mouse.x * 0.75f, mouse.y * 0.75f)); g.setColour (juce::Colours::black.withAlpha (seen)); g.fillPath (p); g.setColour (juce::Colours::white.withAlpha (seen)); g.strokePath (p, juce::PathStrokeType (1.4f)); } }
        auto f = folder.getChildFile (name + (png ? ".png" : ".jpg")); f.deleteFile(); juce::FileOutputStream s (f); if (png) juce::PNGImageFormat().writeImageToStream (im, s); else { juce::JPEGImageFormat j; j.setQuality (0.97f); j.writeImageToStream (im, s); }
    };
    for (int t = 0; t < 3; ++t)
    {
        Secret::forgetForTests(); ShReverbProcessor p; p.prepareToPlay (48000, 512); ShReverbEditor e (p); double at = e.clock(); e.clock = [&at] { return at; }; for (int i = 0; i < 3; ++i) p.choosePreset (i, 0); e.show (t); e.step(); at += 10; e.step(); save (e, juce::String (ID::roomNames[t]) + " before", 1.3333f, {}, 0, true);
        for (int i = 0; i < 3; ++i) { p.put (ID::of (i, ID::size), (float) ShReverbProcessor::longest (i)); if (i != t) p.put (ID::of (i, ID::mix), 1); }
        auto* mix = p.apvts.getParameter (ID::of (t, ID::mix)); const float mix0 = mix->getValue();
        for (int n = 0; n < 480; ++n)
        {
            const float s = (float) n / 60; at += 1 / 60.0; if (s < 1.7f) mix->setValueNotifyingHost (juce::jmap (ease (0.5f, 1.6f, s), mix0, 1.0f));
            e.step(); save (e, juce::String (ID::roomNames[t]) + juce::String (n).paddedLeft ('0', 4), 1.3333f, { Plan::dialX (t, t == 2 ? 2 : 1) + 6, Plan::dialY (s < 1.7f ? mix->getValue() : 1.0f) + 4 }, ease (0, 0.2f, s) * (1 - ease (2.0f, 2.4f, s)), false);
        }
    }
    Secret::setFound();
}

void secret()
{
    title ("The secret code");
    for (int t = 0; t < 3; ++t)
    {
        Secret::forgetForTests(); ShReverbProcessor p; p.prepareToPlay (48000, 512); auto e = std::make_unique<ShReverbEditor> (p); double at = e->clock(); e->clock = [&at] { return at; }; for (int i = 0; i < 3; ++i) p.choosePreset (i, 1); e->show (t); const juce::String room (ID::roomNames[t]);
        const auto wait = [&] (double seconds) { for (double s = 0; s < seconds; s += 1 / 60.0) { at += 1 / 60.0; e->step(); } };
        const auto seen = [&] (const char* name) { for (auto* c : e->getChildComponent (0)->getChildren()) if (c->isVisible() && c->getName() == name) return true; return false; };
        const auto name = [&] (const juce::String& id) { return p.apvts.getParameter (id)->getName (40); };
        wait (6); check (! seen ("Low Cut") && ! seen ("High Cut") && ! seen ("Drone") && name (ID::drone).startsWith ("???") && name ("shadeLowCut").startsWith ("???"), room + ": the three are hidden, also from hosts");
        const float size = p.value (ID::of (t, ID::size)), mix = p.value (ID::of (t, ID::mix));
        for (int i = 3; --i >= 0;) { p.put (ID::of (i, ID::mix), 1); wait (0.4); } for (int i = 0; i < 3; ++i) { check (! Secret::isFound(), "   not found yet"); p.put (ID::of (i, ID::size), 100); wait (0.2); }
        wait (0.4); check (Secret::isFound() && e->isRevealing(), "   every Size and Mix up, in any order: found"); wait (1.0); const auto half = e->scene; wait (1.0); const auto later = e->scene;
        check (half.rise[0] == half.rise[1] && later.rise[0] == later.rise[1] && later.rise[0] > half.rise[0] && later.rise[0] < 1 && (t != 2 || later.rise[2] < later.rise[1]), "   Low Cut and High Cut come up together" + juce::String (t == 2 ? ", Drone after them" : ""));
        check (std::abs (p.value (ID::of (t, ID::size)) - size) < size * 0.01 && std::abs (p.value (ID::of (t, ID::mix)) - mix) < 0.01 && ! p.presetIsChanged (0) && ! p.presetIsChanged (1) && ! p.presetIsChanged (2), "   Size and Mix are back where they were, on every tab");
        wait (1.6); check (e->isRevealing(), "   still going at 3.7 s"); wait (0.4); check (! e->isRevealing() && e->scene.rise[0] == 1 && seen ("Low Cut") && seen ("High Cut") && seen ("Drone") == (t == 2) && name (ID::drone) == "Sheen Drone", "   and all there at 4.1");
        const int other = (t + 1) % 3; e->show (other); wait (0.5); check (e->isRevealing() && e->scene.rise[0] < 0.1f, "   the next tab does it when it's opened"); wait (4); check (! e->isRevealing(), "   once");
        for (int i = 0; i < 3; ++i) { p.put (ID::of (i, ID::mix), 1); p.put (ID::of (i, ID::size), 100); } wait (2); check (p.value ("shadeMix") == 1, "   after that the code is just settings");
        e = nullptr; ShReverbProcessor q; ShReverbEditor f (q); check (f.scene.rise[0] == 1, "   and a new window has them from the start");
    }
    {
        Secret::forgetForTests(); ShReverbProcessor p; auto e = std::make_unique<ShReverbEditor> (p); double at = e->clock(); e->clock = [&at] { return at; }; for (int i = 0; i < 3; ++i) { p.put (ID::of (i, ID::mix), 1); p.put (ID::of (i, ID::size), 100); } for (int i = 0; i < 60; ++i) { at += 1 / 60.0; e->step(); }
        const bool going = e->isRevealing(); e = nullptr; check (going && std::abs (p.value ("shadeMix") - 0.4f) < 0.001f && std::abs (p.value ("shadeSize") - 3) < 0.01f && std::abs (p.value ("sheenMix") - 0.4f) < 0.001f, "closing the window halfway puts the knobs back too");
    }
    {
        Secret::forgetForTests(); ShReverbProcessor p; p.put ("shadeLowCut", 200); p.put (ID::drone, 1); ShReverbEditor e (p); e.step(); const bool low = e.scene.rise[1] == 1 && e.scene.rise[0] == 0; e.show (2); e.step(); const bool held = e.scene.rise[2] == 1; p.put (ID::drone, 0); e.step();
        check (low && held && e.scene.rise[2] == 1 && ! Secret::isFound(), "one that a song uses can be seen without the code, so it can be turned off");
    }
    Secret::setFound();
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    Secret::folder() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ShReverb tests " + juce::Uuid().toString()); Secret::setFound();       // never the real one
    struct Tidy { ~Tidy() { Secret::folder().deleteRecursively(); } } tidy;
    if (argc > 1 && juce::String (argv[1]) == "width") { delayAndWidth(); widths(); }
    else if (argc > 1 && juce::String (argv[1]) == "cuts") { colours(); cuts(); }
    else if (argc > 1 && juce::String (argv[1]) == "windows") { opening(); still(); switching(); secret(); windows(); }
    else if (argc > 1 && juce::String (argv[1]) == "color") colours();
    else if (argc > 1 && juce::String (argv[1]) == "turning") turning();
    else if (argc > 2 && juce::String (argv[1]) == "film") film (juce::File (argv[2]));
    else if (argc > 1) pictures (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]), argc > 2);
    else { dry(); lengths(); delayAndWidth(); widths(); colours(); cuts(); presetsPlay(); ducking(); presence(); droning(); hosts(); opening(); still(); switching(); secret(); windows(); load(); }
    std::cout << "\n" << (failed == 0 ? juce::String ("All good.") : juce::String (failed) + " failed.") << std::endl;
    return failed == 0 ? 0 : 1;
}
