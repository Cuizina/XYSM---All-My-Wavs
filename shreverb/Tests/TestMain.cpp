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
    explicit Rig (double rate = 48000, int size = 256) : fs (rate), block (size) { for (int i = 0; i < 3; ++i) { choosePreset (i, 0); put (ID::of (i, ID::on), 0); } setRateAndBufferSizeDetails (fs, block); prepareToPlay (fs, block); }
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
    // The three reverbs are added to it and nothing else: with Dry off, exactly the dry sound is missing.
    Buffer with = in, without = in;
    { Rig r; r.only (0, true).with ("shadeOn", 1).with ("sheenOn", 1); r.prepareToPlay (48000, 256); r.run (with); } { Rig r; r.only (0, false).with ("shadeOn", 1).with ("sheenOn", 1); r.prepareToPlay (48000, 256); r.run (without); }
    double worst = 0; for (int i = 4800; i < in.getNumSamples(); ++i) worst = std::max (worst, (double) std::abs (with.getSample (0, i) - without.getSample (0, i) - in.getSample (0, i)));
    check (worst < 2e-6, "all three on: the dry sound is still in there untouched (off by " + n1 (dB (worst)) + " dB)");
    auto mute = in; { Rig r; r.with ("dry", 0); r.prepareToPlay (48000, 256); r.run (mute); check (rms (mute, 0.2, 1, 48000) < 1e-6, "Dry off and nothing on: silence"); }
}

void lengths()
{
    title ("Size is the real length");
    struct Try { int room; float seconds; }; const Try tries[] = { { 0, 0.2f }, { 0, 0.75f }, { 0, 1.2f }, { 1, 0.6f }, { 1, 2.0f }, { 1, 6.0f }, { 2, 3.0f }, { 2, 10.0f } };
    for (const auto& t : tries)
        for (const double fs : { 44100.0, 96000.0 })
        {
            if (fs > 50000 && t.seconds > 3) continue;
            auto b = click (0.2 + t.seconds * 1.1, fs); Rig r (fs); r.only (t.room).with ((juce::String (ID::rooms[t.room]) + "Size").toRawUTF8(), t.seconds).with ((juce::String (ID::rooms[t.room]) + "Duck").toRawUTF8(), 0).with ((juce::String (ID::rooms[t.room]) + "Color").toRawUTF8(), 0.5f).with ((juce::String (ID::rooms[t.room]) + "Presence").toRawUTF8(), 0).with (ID::sheen, 0); r.prepareToPlay (fs, 256); r.run (b);
            const double s = decay (b, fs, 1000); check (std::abs (s / t.seconds - 1) < 0.17, juce::String (ID::roomNames[t.room]) + " at " + juce::String (t.seconds, 2) + " s, " + n1 (fs / 1000) + " kHz: " + juce::String (s, 2) + " s");
        }
    check (Rig::longest (0) < Rig::longest (1) && Rig::longest (1) < Rig::longest (2), "Shadow's longest is shorter than Shade's, and Shade's than Sheen's");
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
    const auto play = [&] (int room, float duck, bool sideSounds, bool dryKey, bool reverbKey)
    {
        // Two bursts: the tail of the first is still ringing when the second one (or the sidechain) comes.
        Buffer b (4, (int) (3 * fs)); b.clear(); auto a = noise (3, fs, 0.5f, 1.0); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, a, c, 0, a.getNumSamples());
        if (sideSounds) for (int c = 2; c < 4; ++c) b.setSample (c, 0, 0.001f);
        if (sideSounds) for (int c = 2; c < 4; ++c) for (int i = (int) (1.4 * fs); i < (int) (1.8 * fs); ++i) b.setSample (c, i, 0.5f * std::sin ((float) i * 0.01f));
        Rig r (fs); auto l = r.getBusesLayout(); l.inputBuses.getReference (1) = juce::AudioChannelSet::stereo(); if (! r.setBusesLayout (l)) check (false, "takes a stereo sidechain");
        r.only (room).with (ID::duckDry, dryKey ? 1.0f : 0.0f).with (ID::duckReverbs, reverbKey ? 1.0f : 0.0f); if (reverbKey) r.with ("shadeOn", 1).with ("shadeMix", 0.5f).with ("shadeDuck", 0);
        r.put (ID::of (room, ID::duck), duck); r.put (ID::of (room, ID::presence), 0); r.put (ID::of (room, ID::size), room == 0 ? 1.2f : 4.0f); r.prepareToPlay (fs, 256); r.run (b);
        return b;
    };
    for (int room = 0; room < 3; ++room)
    {
        const auto open = play (room, 0, false, true, false), down = play (room, 1, false, true, false), side = play (room, 1, true, true, false);
        const auto gap = [&] (const Buffer& b, double from, double to) { return dB (rms (b, from, to, fs)) - dB (rms (open, from, to, fs)); };
        const juce::String name (ID::roomNames[room]);
        check (gap (down, 0.4, 1.0) < -22 && gap (down, 1.2, 1.4) > -3, name + ": " + n1 (gap (down, 0.4, 1.0)) + " dB while the dry plays, " + n1 (gap (down, 1.2, 1.4)) + " right after");
        check (gap (side, 0.4, 1.0) > -0.5 && gap (side, 1.45, 1.8) < -22 && gap (side, 2.0, 2.2) > -3, name + " with another track picked: " + n1 (gap (side, 0.4, 1.0)) + " dB under the dry, " + n1 (gap (side, 1.45, 1.8)) + " under that one");
    }
    // Sheen can wait for the other reverbs: they keep it down after the dry has stopped.
    Rig quiet; quiet.only (2).with (ID::duckDry, 0).with (ID::duckReverbs, 1).with ("sheenDuck", 1); auto alone = noise (2, fs, 0.5f, 1.0); quiet.prepareToPlay (fs, 256); quiet.run (alone);
    Rig busy; busy.only (2).with (ID::duckDry, 0).with (ID::duckReverbs, 1).with ("sheenDuck", 1).with ("shadeOn", 1).with ("shadeMix", 0.6f).with ("shadeDuck", 0).with ("shadeSize", 4); busy.prepareToPlay (fs, 256); auto both = noise (2, fs, 0.5f, 1.0); busy.run (both, [&] (double) {});
    check (busy.engine.ducked[2] > 0.5f && quiet.engine.ducked[2] < 0.01f, "Sheen on Reverbs ducks under Shade's tail, and not when it's alone");
    // A plug-in can't see whether a track is picked, only what comes in. With none picked that is silence, or in Logic the track itself.
    const auto sided = [fs] (Rig& r, double seconds, float dryLevel, std::function<float (double)> other) { auto a = noise (seconds, fs, dryLevel); Buffer b (4, a.getNumSamples()); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, a, c, 0, a.getNumSamples()); for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 2; c < 4; ++c) b.setSample (c, i, other ? other (i / fs) * std::sin ((float) i * 0.02f) : b.getSample (c - 2, i)); r.run (b); return r.engine.ducked[0].load(); };
    const auto open = [fs] (Rig& r) { auto l = r.getBusesLayout(); l.inputBuses.getReference (1) = juce::AudioChannelSet::stereo(); r.setBusesLayout (l); r.only (0).with ("shadowDuck", 1); r.prepareToPlay (fs, 256); };
    { Rig r; open (r); check (sided (r, 1, 0.5f, [] (double) { return 0.0f; }) > 0.9f, "no track picked, host sends silence: Duck follows the dry sound"); }
    { Rig r; open (r); check (sided (r, 1, 0.5f, {}) > 0.9f, "no track picked, host sends the track itself (Logic): Duck follows the dry sound"); }
    { Rig r; r.only (0).with ("shadowDuck", 1); auto b = noise (1, fs, 0.5f); r.prepareToPlay (fs, 256); r.run (b); check (r.engine.ducked[0] > 0.9f, "no sidechain at all: Duck follows the dry sound"); }
    {
        Rig r; open (r); const auto kick = [] (double t) { return t < 0.1 ? 0.5f : 0.0f; }; const float gap = sided (r, 20, 0.5f, kick); check (gap < 0.01f, "another track with a 20 s break: nothing ducks in the break");
        juce::MemoryBlock song; r.getStateInformation (song); Rig again; open (again); again.setStateInformation (song.getData(), (int) song.getSize()); again.only (0).with ("shadowDuck", 1); check (sided (again, 1, 0.5f, [] (double) { return 0.0f; }) < 0.01f, "and a song opened again remembers it, before that track's first sound");
        check (sided (r, 12, 0.5f, [] (double) { return 0.0f; }) > 0.9f, "picking none again: back to the dry sound after half a minute");
    }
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
    auto b = noise (25, fs, 0.9f, 20); Rig r; r.only (2).with ("sheenSize", 20).with ("sheenAmount", 1).with ("sheenDuck", 0).with ("sheenMix", 0.5f).with ("sheenColor", 1); r.prepareToPlay (fs, 256); r.run (b);
    check (clean (b, 6) && rms (b, 16, 20, fs) < 1.6 * rms (b, 9, 13, fs), "full Sheen, 20 s long, 20 seconds of loud noise: settles, never runs away (peak " + n1 (dB (b.getMagnitude (0, b.getNumSamples()))) + " dB)");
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
    using Set = juce::AudioChannelSet; const auto fits = [] (Set in, Set side, Set out) { Rig r; ShReverbProcessor::BusesLayout l; l.inputBuses.add (in); l.inputBuses.add (side); l.outputBuses.add (out); return r.setBusesLayout (l); };
    check (fits (Set::mono(), Set::disabled(), Set::mono()) && fits (Set::mono(), Set::disabled(), Set::stereo()) && fits (Set::stereo(), Set::stereo(), Set::stereo()) && fits (Set::mono(), Set::mono(), Set::stereo()), "mono, mono to stereo and stereo, with and without a sidechain");
    check (! fits (Set::stereo(), Set::disabled(), Set::mono()) && ! fits (Set::create5point1(), Set::disabled(), Set::create5point1()), "and no others");
    { Rig r; check (r.getBus (true, 1) != nullptr && ! r.getBus (true, 1)->isEnabled(), "the sidechain input starts switched off, so Logic shows its Side Chain menu"); }
    for (const bool wide : { false, true })
        for (const bool side : { false, true })
        {
            Rig r; ShReverbProcessor::BusesLayout l; l.inputBuses.add (Set::mono()); l.inputBuses.add (side ? Set::mono() : Set::disabled()); l.outputBuses.add (wide ? Set::stereo() : Set::mono()); r.setBusesLayout (l); r.only (0, true).with ("shadowDuck", 1).with ("shadowMix", 1); r.prepareToPlay (48000, 256);
            Buffer b (juce::jmax (r.getTotalNumInputChannels(), r.getTotalNumOutputChannels()), 48000); b.clear(); b.setSample (0, 100, 0.8f); if (side) for (int i = 24000; i < 48000; ++i) b.setSample (1, i, 0.7f * std::sin ((float) i * 0.02f)); r.run (b);
            const double tail = rms (b, 0.05, 0.45, 48000), later = b.getMagnitude (b.getNumChannels() - 1, 40000, 8000);
            check (tail > 1e-4 && later < 0.05 && (! side || r.engine.ducked[0] > 0.9f), juce::String ("mono to ") + (wide ? "stereo" : "mono") + (side ? ", mono sidechain: it ducks, and the other track is never heard" : ": there's a tail"));
        }
    { Rig r (48000, 64); r.only (0, true); auto b = noise (0.5, 48000, 0.5f); juce::MidiBuffer m; r.processBlock (b, m); Buffer none (2, 0); r.processBlock (none, m); check (clean (b), "a block far bigger than promised, and an empty one"); }
    {
        Rig a; a.choosePreset (0, 3); a.choosePreset (2, 5); a.put ("sheenMix", 0.77f); a.put (ID::dry, 0); a.useSide = true; a.put (ID::drone, 1); a.tab = 2; juce::MemoryBlock data; a.getStateInformation (data); ShReverbProcessor b; b.setStateInformation (data.getData(), (int) data.getSize());
        bool all = true; for (auto* p : a.getParameters()) { auto* q = b.getParameters()[p->getParameterIndex()]; const bool drone = p == a.apvts.getParameter (ID::drone); all = all && std::abs (q->getValue() - (drone ? 0.0f : p->getValue())) < 1e-5f; }
        check (all && b.tab == 2 && b.useSide && b.presetOf (0) == 3 && b.presetOf (2) == 5, "a saved song opens the same, on the same tab, with Drone let go"); b.setStateInformation ("junk", 4);
    }
    {
        // Every knob turned while a low note plays. Anything sudden in it would be a click.
        const double fs = 48000; double worst = 0; juce::String which;
        for (int room = 0; room < 3; ++room)
            for (const char* what : { "Size", "Color", "Duck", "Move", "Presence", "Mix", "On" })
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

// The picture is still, and only Size, Color, Sheen and the on dots change it.
void still()
{
    title ("The picture keeps still");
    ShReverbProcessor p; p.prepareToPlay (48000, 512); ShReverbEditor e (p); for (int t = 0; t < 3; ++t) p.choosePreset (t, 0);
    auto loud = noise (0.2, 48000, 0.5f); juce::MidiBuffer m;
    const auto play = [&] { int moved = 0; for (int i = 0; i < 60; ++i) { juce::AudioBuffer<float> b (p.getTotalNumInputChannels(), 512); b.clear(); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, loud, c, (i % 10) * 512, 512); p.processBlock (b, m); const auto was = e.scene; e.step(); moved += ! (was == e.scene); } return moved; };
    for (int t = 0; t < 3; ++t)
    {
        const juce::String room (ID::roomNames[t]); p.put (ID::of (t, ID::on), 1); e.show (t); e.step(); const auto was = e.scene;
        for (auto* what : { ID::move, ID::duck, ID::presence, ID::mix }) p.put (ID::of (t, what), 1);
        if (t == 2) p.put (ID::drone, 1);
        e.step(); check (e.scene == was && play() == 0, room + ": nothing moves while it plays, with Move, Duck, Presence and Mix all the way up");
        p.put (ID::of (t, ID::size), was.seconds * 0.8f); e.step(); check (e.scene.seconds < was.seconds && Plan::length (e.scene.seconds) < Plan::length (was.seconds) - 5, room + ": a smaller Size makes the shadow shorter");
    }
}

void opening()
{
    title ("Opening");
    ShReverbProcessor made; const auto isOn = [] (ShReverbProcessor& p, int t) { return p.value (ID::of (t, ID::on)) > 0.5f; };
    check (made.tab == 1 && ! isOn (made, 0) && isOn (made, 1) && ! isOn (made, 2), "a new one opens on Shade, with only Shade on");
    const auto is = [&] (const char* id, float v) { return std::abs (made.value (id) - v) < 0.001f; }; bool plain = is ("shadeSize", 3) && is ("shadeMix", 0.4f) && is ("shadowMix", 0) && is ("sheenMix", 0) && is (ID::sheen, 0) && is (ID::drone, 0) && is (ID::dry, 1);
    for (int t = 0; t < 3; ++t) plain = plain && is (ID::of (t, ID::color).toRawUTF8(), 0.5f) && is (ID::of (t, ID::duck).toRawUTF8(), 0) && is (ID::of (t, ID::move).toRawUTF8(), 0) && is (ID::of (t, ID::presence).toRawUTF8(), 0) && ! made.presetIsChanged (t);
    check (plain, "Shade at 3 seconds and 40%, the rest at 0, Color in the middle");
    juce::MemoryBlock song; made.getStateInformation (song); const auto saved = juce::AudioProcessor::getXmlFromBinary (song.getData(), (int) song.getSize()); int kept = 0; for (auto* one : saved->getChildIterator()) kept += one->hasAttribute ("value");
    check (kept == made.getParameters().size(), "a song keeps every setting, also the untouched ones");
    // What 1.0 saved for a new one: on Shadow, with only Shadow on.
    made.tab = 0; made.put ("shadowOn", 1); made.put ("shadeOn", 0); made.getStateInformation (song); ShReverbProcessor old; old.setStateInformation (song.getData(), (int) song.getSize());
    check (old.tab == 0 && isOn (old, 0) && ! isOn (old, 1), "a song from before keeps its own tab and reverbs");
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

void pictures (const juce::File& folder, bool inLog)
{
    title ("The window");
    folder.createDirectory();
    // Drawn the way the system draws it. With transparency, since a Mac can't draw into 24-bit pictures, which is what a snapshot of an opaque window is.
    const auto snapshot = [] (ShReverbEditor& e, float scale) { juce::Image im (juce::Image::ARGB, juce::roundToInt ((float) e.getWidth() * scale), juce::roundToInt ((float) e.getHeight() * scale), true, juce::NativeImageType()); { juce::Graphics g (im); g.addTransform (juce::AffineTransform::scale (scale)); e.paintEntireComponent (g, true); } return im; };
    const auto save = [&] (ShReverbEditor& e, const juce::String& name, float scale = 1.3333f) { e.step(); auto f = folder.getChildFile (name + ".png"); f.deleteFile(); juce::FileOutputStream s (f); juce::PNGImageFormat().writeImageToStream (snapshot (e, scale), s); };
    for (int t = 0; t < 3; ++t)
    {
        ShReverbProcessor p; p.prepareToPlay (48000, 512); ShReverbEditor e (p); p.choosePreset (t, 0); e.show (t); save (e, juce::String (ID::roomNames[t]));
        {
            // What reaches the screen has to be what was drawn: compared in a grid over the whole window, away from the words.
            const auto shown = snapshot (e, 1.3333f), drawn = juce::SoftwareImageType().convert (e.light.render (e.scene, (float) shown.getWidth() / Plan::wide));
            const auto show = [] (const juce::Image& i, const char* name) { juce::MemoryOutputStream m; juce::JPEGImageFormat j; j.setQuality (0.6f); const auto soft = juce::SoftwareImageType().convert (i); juce::Image small (juce::Image::RGB, 500, 313, true, juce::SoftwareImageType()); { juce::Graphics g (small); g.drawImage (soft, small.getBounds().toFloat()); } j.writeImageToStream (small, m); std::cout << "PICTURE " << name << " " << juce::Base64::toBase64 (m.getData(), m.getDataSize()) << std::endl; };
            if (inLog) { show (shown, "shown"); show (drawn, "drawn"); }
            int same = 0, all = 0; float least = 1, most = 0; for (int y = 160; y < shown.getHeight(); y += 40) for (int x = 20; x < shown.getWidth(); x += 40) { const auto a = shown.getPixelAt (x, y), b = drawn.getPixelAt (x, y); ++all; same += std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue()) < 40; least = std::min (least, a.getBrightness()); most = std::max (most, a.getBrightness()); }
            check (same > all * 9 / 10 && most - least > 0.15f, juce::String (ID::roomNames[t]) + ": the window shows the picture (" + juce::String (same) + " of " + juce::String (all) + " places, brightness " + juce::String (least, 2) + " to " + juce::String (most, 2) + ")");
        }
        double sum = 0; for (int i = 0; i < 20; ++i) { e.scene.seconds *= 0.99f; e.light.render (e.scene, 1.5f); sum += e.light.lastWork; } std::cout << "     " << ID::roomNames[t] << ": a new picture takes " << n1 (sum / 20) << " ms at a sharp screen's size" << std::endl;
    }
    ShReverbProcessor p; p.prepareToPlay (48000, 512); ShReverbEditor e (p);
    e.show (0); save (e, "Shadow off"); p.put ("shadowOn", 1); p.put ("shadowSize", 0.1f); p.put ("shadowColor", 0); save (e, "Shadow shortest, warm"); p.put ("shadowSize", 1.2f); p.put ("shadowColor", 1); save (e, "Shadow longest, cold");
    p.choosePreset (1, 0); e.show (1); p.put ("shadeSize", 6); p.put ("shadeMix", 1); save (e, "Shade longest"); p.choosePreset (2, 12); e.show (2); p.put (ID::drone, 1); save (e, "Sheen drone");
    p.put ("sheenSize", 20); p.put ("sheenColor", 0); e.setSize (ShReverbEditor::narrowest, ShReverbEditor::narrowest * 940 / 1500); save (e, "Sheen smallest", 2);
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 1 && juce::String (argv[1]) == "windows") { opening(); still(); windows(); }
    else if (argc > 1) pictures (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]), argc > 2);
    else { dry(); lengths(); presetsPlay(); ducking(); presence(); droning(); hosts(); opening(); still(); windows(); load(); }
    std::cout << "\n" << (failed == 0 ? juce::String ("All good.") : juce::String (failed) + " failed.") << std::endl;
    return failed == 0 ? 0 : 1;
}
