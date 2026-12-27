// Offline checks for Ghost Echo: runs audio through the processor, measures it,
// times it, and renders pictures of the interface. Build with -DGHOST_ECHO_TESTS=ON.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    using Buffer = juce::AudioBuffer<float>;
    constexpr double twoPi = juce::MathConstants<double>::twoPi;
    constexpr int sec = 48000;

    struct Settings { float dry = 0, wet = 1, feedback = 0, color = 0, widener = 0, reverb = 0, presence = 0; int rhythm = 6; bool plain = false; float sidechain = 0; float formant = 0; };

    void apply (GhostEchoProcessor& p, const Settings& s)
    {
        auto set = [&p] (const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set (ParamIDs::dry, s.dry);           set (ParamIDs::wet, s.wet);         set (ParamIDs::feedback, s.feedback);
        set (ParamIDs::color, s.color);       set (ParamIDs::widener, s.widener); set (ParamIDs::reverb, s.reverb);
        set (ParamIDs::presence, s.presence); set (ParamIDs::rhythm, (float) s.rhythm);
        set (ParamIDs::sidechain, s.sidechain);
        set (ParamIDs::formant, s.formant);
        set (ParamIDs::colorBypass, s.plain ? 1.0f : 0.0f);
    }

    Settings settingsOf (const FactoryPreset& f) { return { f.dry, f.wet, f.feedback, f.color, f.widener, f.reverb, f.presence, f.rhythm }; }

    struct Tempo : juce::AudioPlayHead
    {
        double bpm = 120.0;
        juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); return i; }
    };

    // `during` is called before each block, to turn knobs while sound is running.
    Buffer run (const Settings& s, const Buffer& input, double fs = 48000.0, int block = 512, double bpm = 120.0,
                std::function<void (GhostEchoProcessor&, Tempo&, int)> during = {})
    {
        GhostEchoProcessor p;
        Tempo tempo;
        tempo.bpm = bpm;
        p.setPlayHead (&tempo);
        apply (p, s);
        p.setPlayConfigDetails (2, 2, fs, block);
        p.prepareToPlay (fs, block);
        Buffer out (input);
        juce::MidiBuffer midi;
        for (int start = 0; start < out.getNumSamples(); start += block)
        {
            if (during) during (p, tempo, start);
            Buffer view (out.getArrayOfWritePointers(), 2, start, juce::jmin (block, out.getNumSamples() - start));
            p.processBlock (view, midi);
        }
        return out;
    }

    Buffer silence (int n) { Buffer b (2, n); b.clear(); return b; }

    Buffer sine (double hz, float level, int n)
    {
        Buffer b (2, n);
        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < 2; ++ch)
                b.setSample (ch, i, level * (float) std::sin (twoPi * hz * i / sec));
        return b;
    }

    // One short burst of noise, the same on both sides.
    Buffer burst (int n, int length, double lowest = 0.0)
    {
        auto b = silence (n);
        juce::Random rng (5);
        Biquad cut;
        cut.setHighPass (sec, juce::jmax (10.0, lowest), 0.7);
        for (int i = 0; i < length; ++i)
        {
            const float v = cut.process (0.4f * (rng.nextFloat() * 2.0f - 1.0f));
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        return b;
    }

    // Something like a sung phrase: buzzy notes with vowels and gaps, mono, about -18 dBFS.
    Buffer voice (int n)
    {
        auto b = silence (n);
        juce::Random rng (9);
        const double notes[] = { 220, 261.6, 293.7, 220, 196, 261.6, 329.6, 293.7 };
        Biquad one, two, air;
        one.setPeak (sec, 700, 2.0, 14);
        two.setPeak (sec, 2600, 2.5, 12);
        air.setHighPass (sec, 5000, 0.7);
        double ph = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / (double) sec, beat = std::fmod (t, 0.5);
            const int k = (int) (t / 0.5) % 16;
            const bool sings = k < 6;
            const double env = sings ? std::min (1.0, beat / 0.012) * std::exp (-beat * 3.5) * std::min (1.0, (0.5 - beat) / 0.05) : 0.0;
            ph += notes[k % 8] * (1.0 + 0.004 * std::sin (twoPi * 5.2 * t)) / sec;
            ph -= std::floor (ph);
            double s = 0;
            for (int h = 1; h < 40; ++h) s += std::sin (twoPi * ph * h) / h;
            const float hiss = air.process ((float) (rng.nextDouble() * 2 - 1)) * (beat < 0.05 && sings ? 0.35f : 0.02f);
            const float v = 0.14f * two.process (one.process ((float) (env * (0.5 * s + hiss))));
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        return b;
    }

    double rmsDb (const Buffer& b, int ch, int from, int count = -1)
    {
        if (count < 0) count = b.getNumSamples() - from;
        double sum = 0;
        for (int i = from; i < from + count; ++i) sum += (double) b.getSample (ch, i) * b.getSample (ch, i);
        return 10.0 * std::log10 (sum / count + 1e-30);
    }

    // Level in a frequency band.
    double bandDb (Buffer b, double lo, double hi, int from, int count, int ch = 0)
    {
        Biquad f[4];
        f[0].setHighPass (sec, lo, 0.54); f[1].setHighPass (sec, lo, 1.31);
        f[2].setLowPass (sec, hi, 0.54);  f[3].setLowPass (sec, hi, 1.31);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            float v = b.getSample (ch, i);
            for (auto& q : f) v = q.process (v);
            b.setSample (ch, i, v);
        }
        return rmsDb (b, ch, from, count);
    }

    double toneDb (const Buffer& b, double hz, int from)
    {
        double re = 0, im = 0, w = 0;
        const int n = b.getNumSamples() - from;
        for (int i = 0; i < n; ++i)
        {
            const double win = 0.5 - 0.5 * std::cos (twoPi * i / n);
            re += win * b.getSample (0, i + from) * std::cos (twoPi * hz * i / sec);
            im += win * b.getSample (0, i + from) * std::sin (twoPi * hz * i / sec);
            w += win;
        }
        return 20.0 * std::log10 (2.0 * std::sqrt (re * re + im * im) / w + 1e-15);
    }

    double thdDb (const Buffer& b, double hz, int from)
    {
        double p = 0;
        for (int h = 2; h * hz < 20000.0 && h < 30; ++h) p += std::pow (10.0, toneDb (b, h * hz, from) / 10.0);
        return 10.0 * std::log10 (p) - toneDb (b, hz, from);
    }

    // How alike left and right are: 1 = mono, 0 = unrelated.
    double alike (const Buffer& b, int from)
    {
        double lr = 0, ll = 0, rr = 0;
        for (int i = from; i < b.getNumSamples(); ++i) { const double l = b.getSample (0, i), r = b.getSample (1, i); lr += l * r; ll += l * l; rr += r * r; }
        return lr / std::sqrt (ll * rr + 1e-30);
    }

    double worstStep (const Buffer& b, int from, int to)
    {
        double worst = 0;
        for (int i = from + 2; i < to; ++i)
            worst = juce::jmax (worst, (double) std::abs (b.getSample (0, i) - 2 * b.getSample (0, i - 1) + b.getSample (0, i - 2)));
        return worst;
    }

    bool sane (const Buffer& b, float limit = 6.0f)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (ch, i)) || std::abs (b.getSample (ch, i)) > limit) return false;
        return true;
    }

    void writeWav (const Buffer& b, const juce::File& f)
    {
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
        if (auto writer = juce::WavAudioFormat().createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000)
                                                                          .withNumChannels (2).withBitsPerSample (24)))
            writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    void writePng (const juce::Image& image, const juce::File& f)
    {
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (image, os);
    }

    juce::String db (double v) { return juce::String (v, 1) + " dB"; }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory();
    outDir.createDirectory();
    const bool picturesOnly = argc > 2 && juce::String (argv[2]) == "pictures";

    int failures = 0;
    Secret::folder() = outDir.getChildFile ("secret");        // never the real one
    Secret::forgetForTests();
    auto check = [&] (bool ok, const juce::String& what) { std::cout << (ok ? "PASS " : "FAIL ") << what << std::endl; if (! ok) ++failures; };

    // "live": the real window with its real clocks, from turning the knobs to the end of the scene.
    if (argc > 2 && juce::String (argv[2]) == "live")
    {
        GhostEchoProcessor p;
        const Settings before { 0.7f, 0.8f, 0.3f, 0.3f, 0.4f, 0.35f, 0.4f };
        apply (p, before);
        auto editor = std::make_unique<GhostEchoEditor> (p);
        editor->addToDesktop (0);
        editor->setVisible (true);
        juce::Timer::callAfterDelay (1000, [&] { apply (p, { 0, 0.8f, 1, 0.3f, 0, 0, 1 }); });
        juce::Timer::callAfterDelay (2500, [&] { check (editor->isScenePlaying(), "the code starts the scene"); });
        juce::Timer::callAfterDelay (5000, [&]
        {
            check (std::abs (p.apvts.getRawParameterValue (ParamIDs::dry)->load() - 0.7f) < 0.001f, "the knobs go back while it is dark");
            writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true), outDir.getChildFile ("live-5.png"));
        });
        juce::Timer::callAfterDelay (22500, [&]
        {
            check (! editor->isScenePlaying() && Secret::isFound(), "the scene ends by itself");
            writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true), outDir.getChildFile ("live-end.png"));
            apply (p, { 0, 0.8f, 1, 0.3f, 0, 0, 1 });
        });
        juce::Timer::callAfterDelay (24000, [&]
        {
            check (editor->isScenePlaying(), "and plays again when asked");
            editor = nullptr;
            check (std::abs (p.apvts.getRawParameterValue (ParamIDs::feedback)->load() - 0.3f) < 0.001f, "closing the window halfway puts the knobs back too");
            juce::MessageManager::getInstance()->stopDispatchLoop();
        });
        juce::MessageManager::getInstance()->runDispatchLoop();
        Secret::forgetForTests();
        std::cout << (failures == 0 ? "ALL PASSED" : juce::String (failures) + " FAILED") << std::endl;
        return failures == 0 ? 0 : 1;
    }

    if (! picturesOnly)
    {
    const auto phrase = voice (sec * 8);

    // ---- Rhythms land exactly on the beat --------------------------------------
    for (double bpm : { 120.0, 93.0 })
        for (int r = 0; r < numRhythms; ++r)
        {
            auto click = silence (sec * 6);
            click.setSample (0, 0, 0.5f);
            click.setSample (1, 0, 0.5f);
            Settings s;
            s.rhythm = r; s.feedback = 0.5f;
            const auto out = run (s, click, 48000.0, 512, bpm);
            const int due = juce::roundToInt (rhythms[r].beats * 60.0 / bpm * sec);
            auto peakNear = [&out] (int centre)
            {
                int best = centre - 200;
                for (int i = centre - 200; i < centre + 200; ++i)
                    if (std::abs (out.getSample (0, i)) > std::abs (out.getSample (0, best))) best = i;
                return best - centre;
            };
            const bool second = 2 * due + 200 >= out.getNumSamples() || std::abs (peakNear (2 * due)) <= 4;
            check (out.getMagnitude (0, 0, due) == 0.0f && std::abs (peakNear (due)) <= 2 && second,
                   juce::String (rhythms[r].name) + " at " + juce::String (bpm) + " bpm: echo after " + juce::String (due / 48.0, 1) + " ms");
        }

    {
        const auto out = run ({ 1, 0, 0.5f, -0.5f, 1, 1, 1 }, phrase);
        double worst = 0;
        for (int i = 0; i < phrase.getNumSamples(); ++i) worst = juce::jmax (worst, (double) std::abs (out.getSample (0, i) - phrase.getSample (0, i)));
        check (worst < 1e-12, "Wet down, Dry up: output is the input, with no delay added to the track");
    }

    // ---- Color -----------------------------------------------------------------
    {
        auto click = silence (sec * 4);
        click.setSample (0, 0, 0.5f);
        click.setSample (1, 0, 0.5f);
        auto response = [&] (float knob, int repeat, double hz)
        {
            Settings s; s.color = knob; s.feedback = 0.9f;
            const auto out = run (s, click);
            double re = 0, im = 0;
            for (int i = 0; i < sec / 2; ++i)
            {
                const double v = out.getSample (0, repeat * sec / 2 + i) / 0.5, w = twoPi * hz * i / sec;
                re += v * std::cos (w); im += v * std::sin (w);
            }
            return 10.0 * std::log10 (re * re + im * im) - (repeat - 1) * 20.0 * std::log10 (0.95 * 0.9);
        };
        // Read off the reference EQ picture, knob in the middle.
        double worst = 0;
        for (auto [hz, want] : { std::pair { 30., -13.3 }, std::pair { 51., -8.1 }, std::pair { 100., -3.0 }, std::pair { 200., 0.3 }, std::pair { 400., 2.3 },
                                 std::pair { 675., 2.7 }, std::pair { 1000., 2.4 }, std::pair { 2000., 0.6 }, std::pair { 5000., -4.3 }, std::pair { 8700., -8.5 } })
            worst = juce::jmax (worst, std::abs (response (0, 1, hz) - want));
        check (worst < 1.2, "Color in the middle matches the reference curve (furthest off: " + db (worst) + ")");

        {
            Settings s; s.color = -1; s.feedback = 0.5f; s.plain = true;
            const auto out = run (s, click);
            auto other = out;
            other.setSample (0, sec / 2, 0); other.setSample (0, sec, 0); other.setSample (0, sec * 3 / 2, 0);
            check (std::abs (out.getSample (0, sec / 2) - 0.5f) < 1e-4f && std::abs (out.getSample (0, sec) - 0.2375f) < 1e-4f
                       && other.getMagnitude (0, 0, sec * 3 / 2 + 1000) < 1e-6f,
                   "Color bypassed: every repeat is an exact copy");
        }

        const double middle = rmsDb (run ({ 0, 1, 0.4f }, phrase), 0, sec);
        for (float knob : { -1.0f, -0.75f, -0.5f, 0.5f, 0.75f, 1.0f })
            std::cout << "     Color " << juce::String (knob, 2) << ": voice loudness against the middle " << db (rmsDb (run ({ 0, 1, 0.4f, knob }, phrase), 0, sec) - middle) << "\n";

        for (float knob : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
            for (int repeat : { 1, 4 })
            {
                std::cout << "     Color " << juce::String (knob, 1).paddedLeft (' ', 4) << ", repeat " << repeat << ":";
                double top = -99;
                for (double hz : { 30., 60., 120., 250., 500., 1000., 2000., 4000., 8000., 15000. })
                {
                    const double v = response (knob, repeat, hz);
                    top = juce::jmax (top, v);
                    std::cout << "  " << hz << ":" << juce::String (v, 1);
                }
                std::cout << "\n";
                check (top < 3.5, "no build-up");
            }
    }

    // ---- Presence -----------------------------------------------------------------
    for (float c : { 0.0f, -0.6f, -1.0f })
    {
        Settings s; s.color = c;
        const auto off = run (s, phrase);
        const double low0 = bandDb (off, 150, 500, sec, sec * 3), high0 = bandDb (off, 3000, 9000, sec, sec * 3), all0 = rmsDb (off, 0, sec, sec * 3);
        const float top0 = off.getMagnitude (0, sec, sec * 3);
        for (float v : { 0.5f, 1.0f })
        {
            s.presence = v;
            const auto on = run (s, phrase);
            const double all = rmsDb (on, 0, sec, sec * 3) - all0;
            const double highs = bandDb (on, 3000, 9000, sec, sec * 3) - high0;
            check (highs < 0.3, "Presence adds no high end");
            std::cout << "     Color " << juce::String (c, 1) << " Presence " << v << ": loudness " << db (all)
                      << ", lows " << db (bandDb (on, 150, 500, sec, sec * 3) - low0) << ", highs (3-9 kHz) " << db (bandDb (on, 3000, 9000, sec, sec * 3) - high0)
                      << ", peaks " << db (juce::Decibels::gainToDecibels (on.getMagnitude (0, sec, sec * 3) / top0)) << "\n";
            check (std::abs (all) < 3.0, "Presence holds the loudness");
        }
    }
    for (double hz : { 60.0, 100.0, 1000.0 })
    {
        Settings s; s.presence = 1; s.color = -0.5f;
        const double t = thdDb (run (s, sine (hz, 0.15f, sec * 3)), hz, sec * 2);
        std::cout << "     Presence full, " << hz << " Hz: distortion " << db (t) << "\n";
        const auto held = run (s, sine (hz, 0.15f, sec * 3));
        double top = -200;
        for (int h = 2; h * hz < 20000; ++h) if (h * hz > 4900) top = juce::jmax (top, toneDb (held, h * hz, sec * 2) - toneDb (held, hz, sec * 2));
        std::cout << "       loudest thing it adds over 4.9 kHz: " << db (top) << "\n";
        check (top < -60.0, "no new highs");
        check (t < (hz <= 100.0 ? -40.0 : -24.0), hz <= 100.0 ? "lows stay clean" : "saturation stays subtle");
    }

    // ---- Widener --------------------------------------------------------------------
    for (float v : { 0.0f, 0.25f, 0.5f, 1.0f })
    {
        Settings s; s.widener = v;
        const auto out = run (s, phrase), plain = run ({}, phrase);
        Buffer mono (1, out.getNumSamples());
        double sum = 0, ref = 0;
        for (int i = sec; i < out.getNumSamples(); ++i)
        {
            sum += juce::square (0.5 * (out.getSample (0, i) + out.getSample (1, i)));
            ref += juce::square ((double) plain.getSample (0, i));
        }
        const double a = alike (out, sec), kept = 10 * std::log10 (sum / ref);
        std::cout << "     Widener " << v << ": left/right alike " << juce::String (a, 2) << ", loudness " << db (rmsDb (out, 0, sec) - rmsDb (plain, 0, sec))
                  << " / " << db (rmsDb (out, 1, sec) - rmsDb (plain, 1, sec)) << ", summed to mono " << db (kept) << "\n";
        if (v == 0.0f) check (a > 0.9999, "Widener off leaves a mono echo mono");
        if (v == 1.0f) check (a < 0.5 && kept > -3.0 - 1.5, "Widener full makes a mono sound clearly stereo, and survives mono");
    }

    for (float v : { 0.5f, 1.0f })
    {
        // The chorus itself cancels in mono, so left + right shows just the shelf.
        auto click = silence (sec);
        click.setSample (0, 0, 0.5f); click.setSample (1, 0, 0.5f);
        Settings s; s.plain = true; s.widener = v; s.rhythm = 0;
        const auto out = run (s, click);
        auto level = [&] (double hz)
        {
            double re = 0, im = 0;
            for (int i = 0; i < sec / 2; ++i)
            {
                const double m = out.getSample (0, sec / 8 + i) + out.getSample (1, sec / 8 + i), w = twoPi * hz * i / sec;
                re += m * std::cos (w); im += m * std::sin (w);
            }
            return 10.0 * std::log10 (re * re + im * im);
        };
        const double top = level (12000);
        std::cout << "     Widener " << v << ", tone:";
        for (double hz : { 50., 100., 200., 400., 600., 1000., 2000., 5000. }) std::cout << "  " << hz << ":" << juce::String (level (hz) - top, 2);
        std::cout << "\n";
        check (std::abs (level (100) - top + 2.0 * v) < 0.15 && std::abs (level (5000) - top) < 0.15, "Widener lightens the lows by " + db (2.0 * v));
    }

    // ---- Reverb ------------------------------------------------------------------------
    {
        const auto hit = burst (sec * 6, sec / 50);
        Settings s; s.reverb = 1; s.rhythm = 0; s.plain = true;
        const auto out = run (s, hit);
        Buffer tail (out);                                                  // reverb alone: take out the echo itself
        const auto echoOnly = run ({ 0, 1, 0, 0, 0, 0, 0, 0, true }, hit);
        for (int ch = 0; ch < 2; ++ch) tail.addFrom (ch, 0, echoOnly, ch, 0, tail.getNumSamples(), -0.65f);
        auto decay = [&] (double lo, double hi)
        {
            const double a = bandDb (tail, lo, hi, sec / 2, sec / 5), b = bandDb (tail, lo, hi, sec * 3 / 2, sec / 5);
            return 60.0 / juce::jmax (0.1, a - b);
        };
        const double mid = decay (600, 1600), high = decay (6000, 12000);
        std::cout << "     Reverb length: mids " << juce::String (mid, 2) << " s, highs " << juce::String (high, 2) << " s\n";
        check (std::abs (mid - 2.0) < 0.25, "Reverb lasts 2 seconds");
        const auto level = [&] (double lo, double hi) { return bandDb (tail, lo, hi, 7000, sec) - bandDb (hit, lo, hi, 0, sec / 50); };
        const double m = level (800, 1600);
        std::cout << "     Reverb tone against 1 kHz:";
        for (auto [lo, hi] : { std::pair { 80., 160. }, std::pair { 160., 300. }, std::pair { 400., 600. }, std::pair { 2000., 4000. }, std::pair { 5000., 8000. }, std::pair { 9000., 14000. } })
            std::cout << "  " << lo << "-" << hi << ": " << juce::String (level (lo, hi) - m, 1);
        std::cout << "\n";
        check (level (80, 160) - m < -20.0, "nothing much under 400 Hz in the reverb");
        check (level (5000, 8000) - m < -3.0 && level (5000, 8000) - m > -18.0, "less high end, but still there");
        std::cout << "     Reverb left/right alike: " << juce::String (alike (tail, 8000), 2) << "\n";

        const double base = rmsDb (run ({}, phrase), 0, sec);
        for (float v : { 0.25f, 0.5f, 1.0f })
        {
            Settings r; r.reverb = v;
            std::cout << "     Reverb " << v << ": loudness " << db (rmsDb (run (r, phrase), 0, sec) - base) << "\n";
        }

        // The tail must fade evenly, not ring on one note.
        double worst = -999, mean = 0; int n = 0;
        for (double hz = 500; hz < 3000; hz *= 1.03) { const double t = bandDb (tail, hz / 1.02, hz * 1.02, sec * 3, sec); worst = juce::jmax (worst, t); mean += t; ++n; }
        std::cout << "     Reverb late tail: loudest note " << db (worst - mean / n) << " over the average\n";
        check (worst - mean / n < 9.0, "Reverb doesn't ring");
    }

    // ---- Sidechain -----------------------------------------------------------------------
    {
        // One second of dry tone, one second of silence, with a steady echo underneath.
        const Settings base { 0, 1, 0.9f, 0, 0, 0, 0, 0, true };
        auto in = sine (440.0, 0.2f, sec * 5);
        in.clear (sec, sec);
        in.clear (sec * 3, sec * 2);
        const auto open = run (base, in);
        auto dipAt = [&] (const Buffer& b, int at) { return rmsDb (b, 0, at, 2400) - rmsDb (open, 0, at, 2400); };
        for (float amount : { 0.0f, 0.25f, 0.5f, 1.0f })
        {
            Settings s = base; s.sidechain = amount;
            const auto out = run (s, in);
            const double during = dipAt (out, sec / 2), early = dipAt (out, sec + 7200), after = dipAt (out, sec * 2 - 2400);
            std::cout << "     Sidechain " << amount << ": while the dry plays " << db (during) << ", 150 ms after it stops " << db (early) << ", 1 s after " << db (after) << "\n";
            if (amount == 0.0f)
            {
                double worst = 0;
                for (int i = 0; i < out.getNumSamples(); ++i) worst = juce::jmax (worst, (double) std::abs (out.getSample (0, i) - open.getSample (0, i)));
                check (worst == 0.0, "Sidechain off changes nothing");
            }
            else
                check (std::abs (during + 26.0 * amount) < 1.0 && after > -2.0, "wet dips under the dry and comes back");
        }
        Settings soft = base; soft.sidechain = 1;
        Buffer quiet (in); quiet.applyGain (0.3f);
        check (rmsDb (run (soft, quiet), 0, sec / 2, 2400) - rmsDb (open, 0, sec / 2, 2400) < -30.0, "a quieter track still dips fully");

        // How fast it is: a note of half a second, then nothing or only quiet room sound.
        for (float level : { 0.5f, 0.2f, 0.06f })
            for (float room : { 0.0f, level * 0.04f })
            {
                Sidechain sc;
                sc.setAmount (1.0f);
                sc.prepare (sec);
                const int stop = sec / 2;
                int down = -1, back = -1;
                float shallowest = 0, last = 1, steepest = 0;
                for (int i = 0; i < sec; ++i)
                {
                    const float x = (i < stop ? level : room) * (float) std::sin (i * juce::MathConstants<double>::twoPi * 80.0 / sec);
                    const float g = sc.next (x, x);
                    if (down < 0 && g < 0.1f) down = i;
                    if (i > sec / 4 && i < stop) shallowest = juce::jmax (shallowest, g);
                    if (i > stop && back < 0 && g > 0.89f) back = i - stop;
                    steepest = juce::jmax (steepest, std::abs (g - last));
                    last = g;
                }
                std::cout << "     Sidechain, note at " << db (juce::Decibels::gainToDecibels (level)) << (room > 0 ? " with room sound" : "") << ": ducked in " << down / 48.0
                          << " ms, back in " << back / 48.0 << " ms, steepest " << steepest << ", held at " << db (juce::Decibels::gainToDecibels (shallowest)) << "\n";
                check (down >= 0 && down < sec / 80 && back > 0 && back < sec * 7 / 100 && shallowest < 0.056f && steepest < 0.02f, "Sidechain is quick, steady on low notes, and smooth");
            }

        const auto dryOnly = run ({ 1, 0, 0.9f, 0, 1, 1, 1, 0, false, 1 }, phrase);
        double worst = 0;
        for (int i = 0; i < phrase.getNumSamples(); ++i) worst = juce::jmax (worst, (double) std::abs (dryOnly.getSample (0, i) - phrase.getSample (0, i)));
        check (worst < 1e-12, "Sidechain full never touches the dry");
        writeWav (run ({ 1, 0.5f, 0.6f, 0, 0.3f, 0.3f, 0.3f, 5 }, phrase), outDir.getChildFile ("sidechain-off.wav"));
        writeWav (run ({ 1, 0.5f, 0.6f, 0, 0.3f, 0.3f, 0.3f, 5, false, 0.6f }, phrase), outDir.getChildFile ("sidechain-60.wav"));
    }

    // ---- Formant --------------------------------------------------------------------------
    {
        // A steady buzz on one note through two vowel resonances.
        auto sung = [] (double note, double shift)
        {
            Buffer b (2, sec * 4);
            Biquad one, two;
            one.setPeak (sec, 700 * shift, 4.0, 24);
            two.setPeak (sec, 2200 * shift, 5.0, 24);
            double ph = 0;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                ph += note * (1.0 + 0.003 * std::sin (twoPi * 5.0 * i / sec)) / sec;
                double v = 0;
                for (int h = 1; h * note < 12000; ++h) v += std::sin (twoPi * ph * h) / h;
                const float y = two.process (one.process ((float) (0.02 * v)));
                b.setSample (0, i, y);
                b.setSample (1, i, 0.5f * y);
            }
            return b;
        };
        auto vowel = [] (const Buffer& b, double lo, double hi)        // where the resonance sits
        {
            double best = -999, at = 0;
            for (double hz = lo; hz < hi; hz *= 1.03) { const double v = bandDb (b, hz / 1.12, hz * 1.12, sec * 2, sec); if (v > best) { best = v; at = hz; } }
            return at;
        };
        Settings s; s.plain = true;
        for (double note : { 110.0, 220.0, 330.0 })
        {
            const auto in = sung (note, 1.0);
            const auto off = run (s, in);
            for (float f : { -1.0f, -0.5f, 0.5f, 1.0f })
            {
                Settings t = s; t.formant = f;
                const auto out = run (t, in);
                const double want = std::pow (2.0, f * Formant::semitones / 12.0);
                const double moved = vowel (out, 1600 * want, 3000 * want) / vowel (off, 1600, 3000), loud = rmsDb (out, 0, sec * 2, sec) - rmsDb (off, 0, sec * 2, sec);
                double pitch = 0, best = -999;
                for (double hz = note * 0.7; hz < note * 1.45; hz *= 1.005) { const double v = toneDb (out, hz, sec * 2); if (v > best) { best = v; pitch = hz; } }
                const double sides = rmsDb (out, 1, sec * 2, sec) - rmsDb (out, 0, sec * 2, sec);
                std::cout << "     Formant " << juce::String (f, 1) << ", note at " << note << " Hz: vowel moved x" << juce::String (moved, 2) << " (aim x" << juce::String (want, 2)
                          << "), note now at " << juce::String (pitch, 1) << " Hz, loudness " << db (loud) << "\n";
                check (std::abs (std::log2 (moved / want)) < 0.2 && std::abs (pitch / note - 1.0) < 0.015 && std::abs (loud) < 1.5 && std::abs (sides + 6.02) < 0.1,
                       "Formant moves the vowel and keeps the note, the loudness and the stereo picture");
            }
        }

        // The same for every echo, and no later than the echo would have been.
        const auto hit = burst (sec * 4, sec / 10, 200.0);
        Settings t = s; t.feedback = 0.8f; t.rhythm = 6;
        const auto open = run (t, hit);
        t.formant = 0.8f;
        const auto moved = run (t, hit);
        auto tone = [&] (int echo) { const int at = echo * sec / 2; return (bandDb (moved, 3000, 9000, at, 6000) - bandDb (open, 3000, 9000, at, 6000)) - (bandDb (moved, 300, 900, at, 6000) - bandDb (open, 300, 900, at, 6000)); };
        std::cout << "     Formant tilt on echoes 1 to 4: " << db (tone (1)) << ", " << db (tone (2)) << ", " << db (tone (3)) << ", " << db (tone (4)) << "\n";
        check (std::abs (tone (4) - tone (1)) < 0.5, "Formant is the same for every echo");
        double best = -1; int late = 0;
        for (int d = -300; d <= 300; ++d)
        {
            double sum = 0;
            for (int i = sec / 2; i < sec / 2 + 6000; ++i) sum += (double) open.getSample (0, i) * moved.getSample (0, i + d);
            if (sum > best) { best = sum; late = d; }
        }
        check (std::abs (late) <= 4, "Formant echoes stay on the beat (" + juce::String (late) + " samples off)");

        const auto held = sine (200.0, 0.25f, sec * 6);
        const double steady = worstStep (run (s, held), sec * 2, sec * 5);
        const auto turn = run (s, held, 48000, 256, 120, [] (GhostEchoProcessor& p, Tempo&, int at)
        {
            Settings v; v.plain = true; v.formant = (at / 24000) % 3 == 0 ? 0.0f : (float) std::sin (at * 0.0001);
            apply (p, v);
        });
        std::cout << "     roughest step: held " << steady << ", moving Formant and switching it off and on " << worstStep (turn, sec * 2, sec * 6) << "\n";
        check (worstStep (turn, sec * 2, sec * 6) < 4 * steady + 0.001, "moving Formant doesn't click");

        for (float f : { -1.0f, 1.0f })
        {
            Settings v { 0, 1, 0.5f, 0, 0, 0, 0, 5 }; v.formant = f;
            const auto out = run (v, phrase);
            check (sane (out, 1.5f), "Formant on a voice");
            writeWav (out, outDir.getChildFile (f < 0 ? "formant-deeper.wav" : "formant-smaller.wav"));
        }
        for (double fs : { 44100.0, 96000.0, 192000.0 })
        {
            Settings v { 1, 1, 0.9f, -0.5f, 1, 1, 1, 0 }; v.formant = 0.7f;
            check (sane (run (v, burst ((int) fs, (int) fs / 4), fs, 333, 290.0)), "Formant stable at " + juce::String (fs) + " Hz with very short echoes");
        }
    }

    // ---- Feedback never runs away ----------------------------------------------------------
    {
        Settings s { 1, 1, 1, 0, 1, 1, 1, 0 };
        auto loud = burst (sec * 20, sec * 10);
        loud.applyGain (2.0f);
        const auto out = run (s, loud);
        std::cout << "     Everything full, 10 s of loud noise: highest peak " << out.getMagnitude (0, out.getNumSamples()) << "\n";
        check (sane (out, 10.0f) && rmsDb (out, 0, sec * 19) < rmsDb (out, 0, sec * 9, sec), "Feedback at full dies away, never runs away");
    }

    // ---- Smooth controls ---------------------------------------------------------------------
    {
        const auto in = sine (200.0, 0.25f, sec * 6);
        const double steady = worstStep (run ({}, in), sec * 2, sec * 5);
        const auto swap = run ({}, in, 48000, 256, 120, [] (GhostEchoProcessor& p, Tempo&, int at)
        {
            if (at % (sec / 4) < 256) { Settings s; s.rhythm = (at / (sec / 4)) % 7; apply (p, s); }
        });
        const auto tempo = run ({}, in, 48000, 256, 120, [] (GhostEchoProcessor&, Tempo& t, int at) { t.bpm = 120.0 + at / 48000.0 * 6.0; });
        const auto turn = run ({}, in, 48000, 256, 120, [] (GhostEchoProcessor& p, Tempo&, int at)
        {
            const float v = 0.5f - 0.5f * (float) std::cos (at * 0.0002);
            Settings s; s.color = 2 * v - 1; s.widener = v; s.reverb = v; s.wet = v; s.feedback = 0.5f * v; s.sidechain = 1 - v; s.plain = (at / 20000) % 2 == 1;
            apply (p, s);
        });
        std::cout << "     roughest step: held " << steady << ", changing rhythm " << worstStep (swap, sec * 2, sec * 6)
                  << ", speeding up the song " << worstStep (tempo, sec * 2, sec * 6) << ", turning knobs " << worstStep (turn, sec * 2, sec * 6) << "\n";
        check (worstStep (swap, sec * 2, sec * 6) < 3 * steady + 0.001, "changing the rhythm doesn't click");
        check (worstStep (tempo, sec * 2, sec * 6) < 3 * steady + 0.001, "tempo changes don't click");
        check (worstStep (turn, sec * 2, sec * 6) < 4 * steady + 0.001, "turning knobs doesn't click");
    }

    for (double fs : { 44100.0, 96000.0, 192000.0 })
        for (int block : { 1, 37, 1024 })
            if (block > 1 || fs < 50000.0)
                check (sane (run ({ 1, 1, 0.9f, -0.5f, 1, 1, 1, 3 }, burst ((int) fs, (int) fs / 4), fs, block)), "stable at " + juce::String (fs) + " Hz, blocks of " + juce::String (block));
    check (run ({ 1, 1, 1, -1, 1, 1, 1 }, silence (sec * 2)).getMagnitude (0, sec * 2) == 0.0f, "silence in, silence out");

    for (int channels : { 1, 2 })
    {
        GhostEchoProcessor p;
        apply (p, { 1, 1, 0.5f, 0, 1, 1, 0.5f, 0 });
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::mono());
        layout.outputBuses.add (juce::AudioChannelSet::canonicalChannelSet (channels));
        const bool ok = p.setBusesLayout (layout);
        p.prepareToPlay (sec, 512);
        Buffer b (channels, sec);
        b.clear();
        for (int i = 0; i < 2000; ++i) b.setSample (0, i, 0.3f * (float) std::sin (i * 0.1));
        juce::MidiBuffer midi;
        for (int i = 0; i + 512 <= sec; i += 512) { Buffer v (b.getArrayOfWritePointers(), channels, i, 512); p.processBlock (v, midi); }
        check (ok && b.getRMSLevel (channels - 1, 6000, 4000) > 0.001f, juce::String ("works mono in, ") + (channels == 1 ? "mono" : "stereo") + " out");
    }

    // ---- The rhythm menu, and songs saved with version 1.0 ------------------------------------
    {
        juce::String menu;
        bool seen[numRhythms] {};
        for (int i : rhythmOrder) { menu << (menu.isEmpty() ? "" : ", ") << rhythms[i].name; seen[i] = true; }
        check (std::all_of (std::begin (seen), std::end (seen), [] (bool b) { return b; }), "rhythm menu: " + menu);

        const char* first[] = { "1/16", "1/8 triplet", "1/16 dotted", "1/8", "1/4 triplet", "1/8 dotted", "1/4", "1/2 triplet", "1/4 dotted", "1/2", "1/1 triplet", "1/2 dotted", "1/1" };
        bool same = numRhythms == 13;
        for (int i = 0; i < 13; ++i) same = same && juce::String (first[i]) == rhythms[i].name;
        check (same, "songs saved with version 1.0 keep their rhythm");

        GhostEchoProcessor p;
        apply (p, { 1, 1, 0, 0, 0, 0, 0, 5, false, 1 });
        auto old = p.apvts.copyState();
        for (int i = old.getNumChildren(); --i >= 0;)
            if (old.getChild (i)["id"].toString() == ParamIDs::sidechain) old.removeChild (i, nullptr);
        juce::MemoryBlock data;
        juce::AudioProcessor::copyXmlToBinary (*old.createXml(), data);
        GhostEchoProcessor q;
        q.setStateInformation (data.getData(), (int) data.getSize());
        check (q.apvts.getRawParameterValue (ParamIDs::sidechain)->load() == 0.0f && q.apvts.getRawParameterValue (ParamIDs::rhythm)->load() == 5.0f,
               "and open with Sidechain off");
    }

    // ---- Presets and saving --------------------------------------------------------------------
    for (int i = 0; i < numFactoryPresets; ++i)
    {
        GhostEchoProcessor p, q;
        p.setCurrentProgram (i);
        juce::MemoryBlock saved;
        p.getStateInformation (saved);
        q.setStateInformation (saved.getData(), (int) saved.getSize());
        const auto out = run (settingsOf (factoryPresets[i]), phrase);
        const double lift = rmsDb (out, 0, 0) - rmsDb (phrase, 0, 0);
        check (! p.presetIsModified() && q.getCurrentProgram() == i && ! q.presetIsModified() && lift < 4.0 && out.getMagnitude (0, out.getNumSamples()) < 1.0f,
               juce::String ("preset ") + factoryPresets[i].name + " (" + factoryPresets[i].use + "), " + db (lift) + " louder than dry");
        writeWav (out, outDir.getChildFile ("preset-" + juce::String (i) + ".wav"));
    }
    writeWav (phrase, outDir.getChildFile ("dry.wav"));

    // ---- CPU -----------------------------------------------------------------------------------
    for (auto [name, s] : { std::pair { "plain echo", Settings {} }, std::pair { "everything on", Settings { 1, 1, 0.8f, -0.6f, 1, 1, 1, 6, false, 0.5f, 0.6f } } })
    {
        const auto in = burst (sec * 20, sec * 20);
        const auto t0 = juce::Time::getHighResolutionTicks();
        run (s, in, 48000.0, 256);
        const double load = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) / 20.0 * 100.0;
        std::cout << "     sound CPU, " << name << ": " << juce::String (load, 2) << "% of one core\n";
        check (load < 10.0, juce::String ("CPU ") + name);
    }
    }

    // ---- The secret code -------------------------------------------------------------------------
    {
        const CodeWatcher::Values normal { 0.35f, 1.0f, 0.2f, 0.3f, 0.4f };
        CodeWatcher w;
        auto hold = [&w] (const CodeWatcher::Values& v, double from, double to, bool dragging = false)
        {
            bool fired = false;
            for (double t = from; t < to; t += 0.033) fired = w.update (v, t, dragging) || fired;
            return fired;
        };
        std::array<int, 5> order { 0, 1, 2, 3, 4 };
        int worked = 0, tried = 0;
        do
        {
            w.start (normal, 0);
            auto v = normal;
            double t = 10;
            bool early = hold (v, 0, t);
            for (int i = 0; i < 5; ++i)
            {
                v[(size_t) order[(size_t) i]] = CodeWatcher::code[(size_t) order[(size_t) i]];
                const bool fired = hold (v, t, t + 2);
                early = early || (fired && i < 4);
                if (i == 4 && fired && ! early && w.whereTheyWere() == normal) ++worked;
                t += 2;
            }
            ++tried;
        } while (std::next_permutation (order.begin(), order.end()));
        check (worked == tried, "the code works in all " + juce::String (tried) + " orders and remembers where the knobs were");

        w.start (CodeWatcher::code, 0);
        check (! hold (CodeWatcher::code, 0, 60), "opening a window that is already on the code does nothing");
        w.start (normal, 0);
        check (! hold (CodeWatcher::code, 1, 5, true) && hold (CodeWatcher::code, 5, 6) && ! hold (CodeWatcher::code, 6, 60), "it waits for the mouse, then plays once");
        w.start ({ 0.35f, 0.0f, 0.2f, 0.3f, 0.4f }, 0);
        hold ({ 0.35f, 0.0f, 0.2f, 0.3f, 0.4f }, 0, 10);
        check (hold (CodeWatcher::code, 10, 12) && w.whereTheyWere()[1] == 0.0f, "Dry stays down for somebody who had it down");

        GhostEchoProcessor p;
        auto* hidden = p.apvts.getParameter (ParamIDs::formant);
        check (! Secret::isFound() && hidden->getName (32) == "???", "hosts don't give Formant away");
        Secret::setFound();
        check (hidden->getName (32) == "Formant" && Secret::folder().getChildFile ("found").existsAsFile(), "once found, it is remembered on this computer");
        Secret::forgetForTests();
    }

    // ---- Pictures ----------------------------------------------------------------------------------
    {
        GhostEchoProcessor p;
        GhostEchoEditor editor (p);
        auto shoot = [&] (const char* name, const Settings& s, int w, float screenScale = 1.0f)
        {
            apply (p, s);
            editor.setSize (w, juce::roundToInt ((float) w * Layout::height / Layout::width));
            editor.refresh();
            writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, screenScale), outDir.getChildFile (name));
        };
        shoot ("locked.png", { 0.7f, 0.8f, 0.3f, 0.3f, 0.4f, 0.35f, 0.4f }, 1536);
        {
            // The hidden scene, played by hand.
            apply (p, { 0.7f, 0.8f, 0.3f, 0.3f, 0.4f, 0.35f, 0.4f });
            GhostEchoEditor stage (p);
            stage.setSize (1536, 1024);
            apply (p, { 0, 0.8f, 1, 0.3f, 0, 0, 1 });
            stage.refresh();
            stage.startScene();
            double slowest = 0, total = 0; int count = 0;
            juce::Image screen (juce::Image::ARGB, 1800, 1200, true, juce::SoftwareImageType());
            for (double t : { 0.0, 0.8, 1.9, 3.5, 5.0, 6.5, 8.0, 9.2, 11.0, 12.5, 14.1, 15.0, 15.7, 16.4, 17.2, 18.3 })
            {
                stage.showScene (t);
                if (t >= 14.0) stage.refresh();
                writePng (stage.createComponentSnapshot (stage.getLocalBounds(), true), outDir.getChildFile ("scene-" + juce::String (t, 1) + ".png"));
            }
            stage.setSize (900, 600);
            stage.showScene (3.0);
            for (double t = 3.0; t < 13.0; t += 1.0 / 60.0)
            {
                const auto t0 = juce::Time::getHighResolutionTicks();
                stage.showScene (t);
                juce::Graphics g (screen);
                g.addTransform (juce::AffineTransform::scale (2.0f));
                stage.paintEntireComponent (g, true);
                const double ms = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1000.0;
                if (count++ > 0) { slowest = juce::jmax (slowest, ms); total += ms; }
            }
            std::cout << "     one frame of the scene (Retina): " << juce::String (total / (count - 1), 1) << " ms, slowest " << juce::String (slowest, 1) << " ms\n";
            check (std::abs (p.apvts.getRawParameterValue (ParamIDs::dry)->load() - 0.7f) < 0.001f && std::abs (p.apvts.getRawParameterValue (ParamIDs::feedback)->load() - 0.3f) < 0.001f
                       && std::abs (p.apvts.getRawParameterValue (ParamIDs::reverb)->load() - 0.35f) < 0.001f && std::abs (p.apvts.getRawParameterValue (ParamIDs::widener)->load() - 0.4f) < 0.001f
                       && std::abs (p.apvts.getRawParameterValue (ParamIDs::presence)->load() - 0.4f) < 0.001f && p.apvts.getRawParameterValue (ParamIDs::formant)->load() == 0.0f,
                   "after the scene the knobs are back where they were, and Formant is in the middle");
        }
        {
            GhostEchoEditor found (p);
            found.setSize (1536, 1024);
            apply (p, { 1, 1, 1, 0.3f, 0.35f, 0, 0.4f, 6, false, 0.5f, -0.48f });
            found.refresh();
            writePng (found.createComponentSnapshot (found.getLocalBounds(), true, 2.0f), outDir.getChildFile ("formant.png"));
        }
        Secret::forgetForTests();
        shoot ("ui-design.png", { 0.62f, 0.62f, 0.64f, 0.28f, 0.64f, 0.64f, 0.64f, 6, false, 0.62f }, 1536);
        shoot ("ui-zero.png", { 0, 0, 0, 0, 0, 0, 0, 5 }, 1536);
        shoot ("ui-full.png", { 1, 1, 1, 1, 1, 1, 1, 2, false, 1 }, 1536);
        shoot ("ui-bypass.png", { 1, 0.35f, 0.35f, -0.5f, 0.3f, 0.2f, 0.5f, 9, true }, 1536);
        shoot ("ui-small.png", { 1, 0.35f, 0.35f, -0.5f, 0.3f, 0.2f, 0.5f, 9, false, 0.4f }, 900);
        p.setCurrentProgram (3);
        shoot ("ui-retina.png", settingsOf (factoryPresets[3]), 1536, 2.0f);

        // The blue ghosts: gone without Wet, one without Feedback, and as in the video.
        shoot ("ghosts-dry.png",   { 0.7f, 0, 1, 0, 0.35f, 1, 0.4f }, 1536);
        shoot ("ghosts-one.png",   { 0.7f, 0.7f, 0, 0, 0.35f, 0, 0.4f }, 1536);
        shoot ("ghosts-sharp.png", { 0.7f, 1, 1, 0, 0.35f, 0, 0.4f }, 1536, 2.0f);
        shoot ("ghosts-soft.png",  { 0.7f, 0.7f, 1, 0, 0.35f, 0.4f, 0.4f }, 1536);
        shoot ("ghosts-smoke.png", { 0.7f, 0.7f, 1, 0, 0.35f, 1, 0.4f }, 1536);

        juce::Image screen (juce::Image::ARGB, 1800, 1200, true, juce::SoftwareImageType());
        editor.setSize (900, 600);
        const auto draw = [&] { juce::Graphics g (screen); g.addTransform (juce::AffineTransform::scale (2.0f)); editor.paintEntireComponent (g, true); };
        draw();
        const auto t0 = juce::Time::getHighResolutionTicks();
        for (int i = 0; i < 20; ++i) draw();
        std::cout << "     drawing the whole window once (Retina): " << juce::String (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 50.0, 1) << " ms\n";

        for (float reverb : { 0.0f, 0.06f, 0.9f })
        {
            const auto t1 = juce::Time::getHighResolutionTicks();
            for (int i = 0; i < 20; ++i) { apply (p, { 0.7f, i % 2 == 0 ? 0.7f : 0.71f, 1, 0, 0.35f, reverb, 0.4f }); editor.refresh(); draw(); }
            std::cout << "     the same with the blue ghosts changing, Reverb " << reverb << ": " << juce::String (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t1) * 50.0, 1) << " ms\n";
        }
        const auto t2 = juce::Time::getHighResolutionTicks();
        { GhostEchoEditor another (p); juce::Graphics g (screen); g.addTransform (juce::AffineTransform::scale (2.0f)); another.paintEntireComponent (g, true); }
        std::cout << "     opening another window: " << juce::String (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t2) * 1000.0, 0) << " ms\n";
    }

    std::cout << (failures == 0 ? "ALL PASSED" : juce::String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
