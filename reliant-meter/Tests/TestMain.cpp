// Offline checks for Reliant Meter: plays sounds through the plug-in, checks what it reads, times it, and
// renders pictures of the window. Build with -DRELIANT_TESTS=ON. Give it a folder name for pictures, and a
// WAV after that to use another sound for them.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
using Buffer = juce::AudioBuffer<float>;
constexpr double twoPi = juce::MathConstants<double>::twoPi;
int failures = 0;

void check (bool ok, const juce::String& what) { std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl; if (! ok) ++failures; }
juce::String f (double v, int d = 1) { return juce::String (v, d); }
bool near (double a, double b, double by) { return std::abs (a - b) <= by; }

Buffer make (int n, std::function<std::pair<double, double> (int)> g) { Buffer b (2, n); for (int i = 0; i < n; ++i) { const auto v = g (i); b.setSample (0, i, (float) v.first); b.setSample (1, i, (float) v.second); } return b; }
double gain (double dB) { return std::pow (10.0, dB / 20); }

void start (ReliantProcessor& p, double fs, int block = 512, int channels = 2) { p.setPlayConfigDetails (channels, channels, fs, block); p.prepareToPlay (fs, block); }
void play (ReliantProcessor& p, Buffer& b, int block = 512, int from = 0, int to = -1)
{
    juce::MidiBuffer midi; if (to < 0) to = b.getNumSamples();
    for (int at = from; at < to; at += block) { Buffer view (b.getArrayOfWritePointers(), b.getNumChannels(), at, juce::jmin (block, to - at)); p.processBlock (view, midi); }
}

// A beat with a kick, bass, a wide chord and hats, for the pictures.
Buffer beat (double fs, int seconds)
{
    juce::Random r (4); double hp = 0, before = 0; const double notes[] { 220, 261.6, 329.6, 493.9 };
    return make ((int) fs * seconds, [&] (int i)
    {
        const double t = i / fs, k = std::fmod (t, 0.6), h = std::fmod (t, 0.15), noise = r.nextDouble() * 2 - 1; hp = 0.6 * (hp + noise - before); before = noise;
        double l = 0.6 * std::sin (twoPi * (46 * k + 5.4 * (1 - std::exp (-28 * k)))) * std::exp (-8 * k) + 0.16 * std::sin (twoPi * 55 * t), q = l; const double duck = 1 - 0.75 * std::exp (-9 * k);
        for (int n = 0; n < 4; ++n) for (int v = 1; v < 9; ++v) { l += 0.035 * duck / v * std::sin (twoPi * notes[n] * 0.997 * v * t + v); q += 0.035 * duck / v * std::sin (twoPi * notes[n] * 1.003 * v * t + 2 * n); }
        const double hat = 0.12 * hp * std::exp (-50 * h); return std::pair (l + hat * 0.6, q + hat);
    });
}

void readings()
{
    std::cout << "The sound\n";
    {
        juce::Random r (1); auto in = make (50000, [&] (int) { return std::pair (r.nextDouble() * 3 - 1.5, r.nextDouble() * 2 - 1); }); Buffer out (in);
        ReliantProcessor p; start (p, 48000); play (p, out, 333); bool same = true; for (int c = 0; c < 2; ++c) same &= std::memcmp (in.getReadPointer (c), out.getReadPointer (c), 50000 * sizeof (float)) == 0;
        check (same && p.getLatencySamples() == 0, "comes out exactly as it went in, with no delay");
    }
    std::cout << "LUFS and true peak\n";
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        auto tone = make ((int) (fs * 5), [&] (int i) { const double v = gain (-23) * std::sin (twoPi * 1000 * i / fs); return std::pair (v, v); });
        ReliantProcessor p; start (p, fs); play (p, tone); auto& m = p.meter;
        check (near (m.now, -23, 0.1) && near (m.threeSeconds, -23, 0.1) && near (m.whole, -23, 0.1), "EBU's -23 dB tone at " + f (fs, 0) + " Hz: " + f (m.now, 2) + ", " + f (m.threeSeconds, 2) + ", " + f (m.whole, 2) + " LUFS");
        // A quarter of the rate, sampled 45 degrees off its peaks: the samples say -3, the sound reaches 0.
        auto between = make ((int) fs, [&] (int i) { const double v = 0.5 * std::sin (twoPi * (0.25 * i + 0.125)) * std::min (1.0, i / 2000.0) * std::min (1.0, (fs - i) / 2000.0); return std::pair (v, 0.0); });
        ReliantProcessor q; start (q, fs); play (q, between); check (near (q.meter.truePeak, -6.02, 0.2), "peaks between the samples: " + f (q.meter.truePeak, 2) + " dB (samples alone say " + f (juce::Decibels::gainToDecibels (between.getMagnitude (0, between.getNumSamples()))) + ")");
    }
    {   // EBU Tech 3341, case 3: 10 s at -36, 60 s at -23, 10 s at -36. The quiet parts must not count.
        auto s = make (48000 * 80, [] (int i) { const double t = i / 48000.0, v = gain (t < 10 || t >= 70 ? -36 : -23) * std::sin (twoPi * 1000 * t); return std::pair (v, v); });
        ReliantProcessor p; start (p, 48000); play (p, s); check (near (p.meter.whole, -23, 0.1), "quiet parts don't pull the whole song down: " + f (p.meter.whole, 2));
        p.meter.startOver = true; auto soft = make (48000 * 4, [] (int i) { const double v = gain (-30) * std::sin (twoPi * 1000 * i / 48000.0); return std::pair (v, v); }); play (p, soft);
        check (near (p.meter.whole, -30, 0.6) && near (p.meter.truePeak, -30, 0.1), "start over forgets the song before: " + f (p.meter.whole, 1) + " LUFS, peak " + f (p.meter.truePeak));
        p.prepareToPlay (48000, 256); check (p.meter.whole > -31, "pressing play again keeps the count");
    }
    std::cout << "Punch, mono, width\n";
    {
        auto at = [] (std::function<std::pair<double, double> (double, double)> g) { juce::Random r (9); auto b = make (48000 * 4, [&] (int i) { return g (i / 48000.0, r.nextDouble() * 2 - 1); }); auto p = std::make_unique<ReliantProcessor>(); start (*p, 48000); play (*p, b); return p; };
        auto s = [] (double hz, double t) { return 0.3 * std::sin (twoPi * hz * t); };
        auto same = at ([&] (double t, double n) { const double v = s (60, t) + s (500, t) + 0.1 * n; return std::pair (v, v); }); auto& a = same->meter;
        check (a.mono > 0.999f && a.width[0] < 0.01f && a.width[1] < 0.01f && a.width[2] < 0.01f, "the same on both sides: solid, no width");
        auto flip = at ([&] (double t, double n) { const double v = s (60, t) + s (500, t) + 0.1 * n; return std::pair (v, -v); }); auto& b = flip->meter;
        check (b.mono < -0.999f && b.width[0] > 0.99f && b.width[1] > 0.99f && b.width[2] > 0.99f, "one side upside down: vanishes in mono, all width");
        auto highs = at ([&] (double t, double) { return std::pair (s (60, t) + s (8000, t), s (60, t) - s (8000, t)); }); auto& c = highs->meter;
        check (c.width[0] < 0.05f && c.width[2] > 0.95f, "wide highs over mono bass: lows " + f (c.width[0], 2) + ", highs " + f (c.width[2], 2));
        auto left = at ([&] (double t, double) { return std::pair (s (500, t), 0.0); }); check (near (left->meter.mono, 0, 0.01), "one side only sits in the middle: " + f (left->meter.mono, 2));
        auto flat = at ([&] (double t, double) { const double v = s (500, t) > 0 ? 0.3 : -0.3; return std::pair (v, v); }), hits = at ([&] (double t, double n) { const double v = 0.8 * n * std::exp (-40 * std::fmod (t, 0.5)); return std::pair (v, v); });
        check (hits->meter.punch > flat->meter.punch + 8, "drums " + f (hits->meter.punch) + " dB, a flat buzz " + f (flat->meter.punch));
        auto none = at ([] (double, double) { return std::pair (0.0, 0.0); }); check (none->meter.whole <= -70 && none->meter.punch < 0 && none->meter.truePeak <= Meter::none, "silence reads as nothing");
    }
    std::cout << "Tracks, songs, speed\n";
    {
        Buffer one (1, 48000 * 4); for (int i = 0; i < one.getNumSamples(); ++i) one.setSample (0, i, (float) (gain (-23) * std::sin (twoPi * 1000 * i / 48000.0)));
        ReliantProcessor p; start (p, 48000, 512, 1); play (p, one); check (near (p.meter.whole, -23, 0.1) && p.meter.mono > 0.99f, "a mono track works too: " + f (p.meter.whole, 2));
        auto bad = make (48000 * 4, [] (int i) { return std::pair (i == 100 ? std::numeric_limits<double>::quiet_NaN() : 0.1 * std::sin (i * 0.1), i == 200 ? std::numeric_limits<double>::infinity() : 0.1 * std::sin (i * 0.1)); });
        ReliantProcessor q; start (q, 48000); play (q, bad); check (std::isfinite (q.meter.now.load()) && q.meter.now > -30, "a broken sample doesn't break the numbers");
        q.view = 2; q.windowWidth = 1500; juce::MemoryBlock kept; q.getStateInformation (kept); ReliantProcessor again; again.setStateInformation (kept.getData(), (int) kept.getSize()); check (again.view == 2 && again.windowWidth == 1500, "the view and the window size are saved with the song");
        for (int block : { 1, 32, 1024 }) { auto b = make (48000 * 4, [] (int i) { const double v = gain (-23) * std::sin (twoPi * 1000 * i / 48000.0); return std::pair (v, v); }); ReliantProcessor r; start (r, 48000, block); play (r, b, block); check (near (r.meter.whole, -23, 0.1), "blocks of " + juce::String (block)); }
        auto b = beat (48000, 20); ReliantProcessor r; start (r, 48000); const auto t = juce::Time::getMillisecondCounterHiRes(); play (r, b); const double pc = (juce::Time::getMillisecondCounterHiRes() - t) / 200; check (pc < 5, f (pc, 2) + "% of one core at 48 kHz");
    }
}

void window (const juce::File* folder, const juce::File* wav)
{
    std::cout << "The window\n";
    double fs = 48000; Buffer b;
    if (wav != nullptr) { juce::AudioFormatManager all; all.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (all.createReaderFor (*wav)); fs = r->sampleRate; b.setSize (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); }
    else b = beat (fs, 14);
    ReliantProcessor p; start (p, fs); std::unique_ptr<juce::AudioProcessorEditor> made (p.createEditor()); auto& e = *dynamic_cast<ReliantEditor*> (made.get());
    int at = 0, frame = 0; float kick = 0;
    auto run = [&] (double until) { while (frame / 60.0 < until) { const int to = std::min (b.getNumSamples(), (int) (++frame / 60.0 * fs)); while (at + 512 <= to) { play (p, b, 512, at, at + 512); at += 512; } e.step (1 / 60.0f); kick = std::max (kick, e.scene.hit); } };
    auto save = [&] (const juce::String& name, juce::Component& c, float scale = 2) { if (folder == nullptr) return; folder->createDirectory(); juce::FileOutputStream out (folder->getChildFile (name + ".png")); out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, scale), out); };
    auto time = [&] (const juce::String& name, juce::Component& c, Stage& stage, juce::Image im)
    {
        double worst = 0, all = 0, own = 0, stagePart = 0; for (int i = 0; i < 12; ++i) { run ((frame + 1) / 60.0); juce::Graphics g (im); g.addTransform (juce::AffineTransform::scale ((float) im.getWidth() / (float) c.getWidth())); const auto t = juce::Time::getMillisecondCounterHiRes(); c.paintEntireComponent (g, true); const double ms = juce::Time::getMillisecondCounterHiRes() - t; if (i > 1) { worst = std::max (worst, ms); all += ms / 10; own += stage.lastWork / 10; stagePart += stage.lastPaint / 10; } }
        std::cout << "        " << name << ": " << f (all) << " ms a picture, worst " << f (worst) << " (working it out " << f (own) << ", handing it over " << f (stagePart - own) << ", the rest " << f (all - stagePart) << ")" << std::endl;
    };
    save ("0-silent", e);
    run (6); for (int v = 0; v < 3; ++v) { e.choose (v); run (frame / 60.0 + 0.5); save (juce::StringArray ("1-spectrum", "2-cloud", "3-wave")[v], e); }
    check (kick > 0.8f, "the logo flashes on the kick (" + f (kick, 2) + ")");
    { int n = 0; bool up = false; for (int i = 0; i < 216; ++i) { run ((frame + 1) / 60.0); if (! up && e.scene.hit > 0.55f) { ++n; up = true; } if (e.scene.hit < 0.3f) up = false; } if (wav == nullptr) check (n == 6, "once for every kick: " + juce::String (n) + " in 6 beats"); }
    FullScreen big (e.scene, e.look); big.setSize (1920, 1080);
    for (int v = 0; v < 3; ++v)
    {
        const juce::String name = juce::StringArray ("spectrum", "cloud", "wave")[v]; e.choose (v); big.stage.choose (v, true); run (frame / 60.0 + 0.5); save ("4-full-" + name, big, 1);
        // The kind of picture the real screen uses, at a MacBook's sizes.
        time (name + ", window", e, e.stage, juce::Image (juce::Image::RGB, 2400, 1440, true)); time (name + ", full screen", big, big.stage, juce::Image (juce::Image::RGB, 3456, 1944, true));
    }
    {   // The real thing, on a desktop.
        e.addToDesktop (0); e.setVisible (true); e.openFullScreen(); const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay(); auto closing = false;
        check (e.big != nullptr && e.big->isOnDesktop() && e.big->getWidth() == d->logicalBounds.toNearestInt().getWidth() && e.big->getHeight() == d->logicalBounds.toNearestInt().getHeight(), "full screen covers the screen");
        if (e.big != nullptr) { e.big->keyPressed (juce::KeyPress ('2')); check (p.view == 1 && e.big->tabs.view == 1, "the 2 key picks Cloud"); run (frame / 60.0 + 0.2); e.big->close = [&closing] { closing = true; }; e.big->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); e.closeFullScreen(); }
        check (closing && e.big == nullptr, "Esc closes it"); e.removeFromDesktop();
    }
    { auto loud = b; loud.applyGain (3); Buffer flipped (loud); for (int i = 0; i < flipped.getNumSamples(); ++i) flipped.setSample (1, i, -flipped.getSample (1, i)); play (p, flipped, 512, 0, (int) fs * 5); e.strip.step (1, true); save ("5-red", e); }
    p.meter.startOver = true;
    for (int i = 0; i < 150; ++i) e.step (1 / 60.0f);
    { float top = 0; for (float v : e.scene.bar) top = std::max (top, v); check (top < 0.01f && e.scene.hit < 0.05f, "the picture settles when the host stops"); }
    for (double other : { 44100.0, 96000.0, 192000.0 })
    {
        auto tone = make ((int) other, [&] (int i) { const double v = 0.25 * std::sin (twoPi * 1000 * i / other); return std::pair (v, v); }); ReliantProcessor q; start (q, other); Scene s (q.meter); int k = 0;
        for (int i = 0; i < 50; ++i) { for (; k + 512 < i * other / 60; k += 512) play (q, tone, 512, k, k + 512); s.step (1 / 60.0f); }
        int best = 0; for (int i = 0; i < Scene::bars; ++i) if (s.bar[i] > s.bar[best]) best = i; const double hz = Scene::lowest * std::pow (Scene::highest / Scene::lowest, (best + 0.5) / Scene::bars); check (hz > 900 && hz < 1100, "1 kHz lands on the right bar at " + f (other, 0) + " Hz (" + f (hz, 0) + ")");
    }
    if (folder != nullptr)
    {
        juce::Image im (juce::Image::ARGB, 700, 420, true); juce::Graphics g (im); g.fillAll (juce::Colours::black); int y = 10;
        for (const auto& words : { e.strip.startOver.getTooltip(), e.grow.getTooltip() }) { const auto r = e.look.getTooltipBounds (words, { 200, 10 }, { 700, 420 }); juce::Graphics::ScopedSaveState s (g); g.setOrigin (20, y); e.look.drawTooltip (g, words, r.getWidth(), r.getHeight()); y += r.getHeight() + 10; }
        juce::FileOutputStream out (folder->getChildFile ("6-hints.png")); out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (im, out);
    }
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    readings();
    const auto here = juce::File::getCurrentWorkingDirectory(); const auto folder = here.getChildFile (argc > 1 ? argv[1] : "x"), wav = here.getChildFile (argc > 2 ? argv[2] : "x");
    window (argc > 1 ? &folder : nullptr, argc > 2 ? &wav : nullptr);
    std::cout << (failures ? juce::String (failures) + " FAILED" : juce::String ("All good")) << std::endl;
    return failures ? 1 : 0;
}
