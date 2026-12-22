// Offline checks for Tape Sht: runs audio through the processor, measures it,
// times it, and renders pictures of the interface. Build with -DTAPE_SHT_TESTS=ON.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    using Buffer = juce::AudioBuffer<float>;
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    struct Settings { float warm = 0, color = 0, rust = 0, wobble = 0, aggression = 0; int mode = 1; };

    void apply (TapeShtProcessor& p, const Settings& s)
    {
        auto set = [&p] (const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set (ParamIDs::warm, s.warm);     set (ParamIDs::color, s.color);
        set (ParamIDs::rust, s.rust);     set (ParamIDs::wobble, s.wobble);
        set (ParamIDs::aggression, s.aggression); set (ParamIDs::wobbleMode, (float) s.mode);
    }

    int lastLatency = 0;

    Buffer run (const Settings& s, const Buffer& input, double fs = 48000.0, int block = 512)
    {
        TapeShtProcessor p;
        apply (p, s);
        p.setPlayConfigDetails (2, 2, fs, block);
        p.prepareToPlay (fs, block);
        lastLatency = p.getLatencySamples();
        Buffer out (input);
        juce::MidiBuffer midi;
        for (int start = 0; start < out.getNumSamples(); start += block)
        {
            Buffer view (out.getArrayOfWritePointers(), 2, start, juce::jmin (block, out.getNumSamples() - start));
            p.processBlock (view, midi);
        }
        return out;
    }

    Buffer sine (double hz, float level, int n, double fs = 48000.0)
    {
        Buffer b (2, n);
        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < 2; ++ch)
                b.setSample (ch, i, level * (float) std::sin (twoPi * hz * i / fs));
        return b;
    }

    // Drums, bass and a chord: 120 bpm, about -18 dBFS average.
    Buffer music (int n, double fs = 48000.0)
    {
        Buffer b (2, n);
        juce::Random rng (3);
        const double chord[] = { 220.0, 277.18, 329.63, 440.0 };
        double kick = 0, hp = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs, beat = std::fmod (t, 0.5), off = std::fmod (t + 0.5, 1.0), hat = std::fmod (t, 0.25);
            kick += (45.0 + 110.0 * std::exp (-beat * 35.0)) / fs;
            const double noise = rng.nextDouble() * 2 - 1;
            const double bright = noise - hp; hp += 0.4 * bright;
            const double drums = 0.40 * std::sin (twoPi * kick) * std::exp (-beat * 9.0)
                               + 0.22 * noise * std::exp (-off * 18.0) + 0.07 * bright * std::exp (-hat * 60.0);
            const double bass = 0.10 * std::sin (twoPi * 55.0 * t);
            double l = 0, r = 0;
            for (int k = 0; k < 4; ++k)
                for (int h = 1; h < 6; ++h)
                {
                    l += std::sin (twoPi * chord[k] * h * t) / (h * h);
                    r += std::sin (twoPi * chord[k] * 1.002 * h * t + k) / (h * h);
                }
            b.setSample (0, i, (float) (drums + bass + 0.035 * l));
            b.setSample (1, i, (float) (drums + bass + 0.035 * r));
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

    // Level of one frequency, in dB, with a Hann window.
    double toneDb (const Buffer& b, double hz, int from, double fs = 48000.0)
    {
        double re = 0, im = 0, w = 0;
        const int n = b.getNumSamples() - from;
        for (int i = 0; i < n; ++i)
        {
            const double win = 0.5 - 0.5 * std::cos (twoPi * i / n);
            re += win * b.getSample (0, i + from) * std::cos (twoPi * hz * i / fs);
            im += win * b.getSample (0, i + from) * std::sin (twoPi * hz * i / fs);
            w += win;
        }
        return 20.0 * std::log10 (2.0 * std::sqrt (re * re + im * im) / w + 1e-15);
    }

    double thdDb (const Buffer& b, double hz, int from)
    {
        double p = 0;
        for (int h = 2; h * hz < 22000.0 && h < 30; ++h) p += std::pow (10.0, toneDb (b, h * hz, from) / 10.0);
        return 10.0 * std::log10 (p) - toneDb (b, hz, from);
    }

    double worstStep (const Buffer& b, int from)
    {
        double worst = 0;
        for (int i = from + 2; i < b.getNumSamples(); ++i)
            worst = juce::jmax (worst, (double) std::abs (b.getSample (0, i) - 2 * b.getSample (0, i - 1) + b.getSample (0, i - 2)));
        return worst;
    }

    bool finite (const Buffer& b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (ch, i)) || std::abs (b.getSample (ch, i)) > 8.0f) return false;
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
    if (argc > 2 && juce::String (argv[2]) == "film")
    {
        // Eight seconds at 25 frames a second: knobs come up one by one, tape running.
        TapeShtProcessor p;
        TapeShtEditor editor (p);
        editor.setSize (1200, juce::roundToInt (1200.0f * Layout::viewH / Layout::viewW));
        for (int f = 0; f < 200; ++f)
        {
            auto up = [f] (float start) { const float t = juce::jlimit (0.0f, 1.0f, ((float) f / 25.0f - start) / 1.2f); return t * t * (3 - 2 * t); };
            if (f < 150)
                apply (p, { 0.8f * up (0.4f), up (1.4f) - 2.0f * up (2.8f), 0.75f * up (4.2f), up (4.2f), 0.6f * up (4.2f), f < 120 ? 1 : 2 });
            else if (f % 20 == 10)
                p.setCurrentProgram (1 + (f - 150) / 20 * 3 % (numFactoryPresets - 1));
            editor.getMachine().advance (0.04f, true, 0.0f);
            editor.getMachine().repaint();
            editor.matchScreen();
            editor.getMachine().matchScreen();
            editor.getMachine().render();
            editor.refresh();
            juce::FileOutputStream os (outDir.getChildFile ("film-" + juce::String (f).paddedLeft ('0', 3) + ".jpg"));
            juce::JPEGImageFormat jpeg;
            jpeg.setQuality (0.92f);
            jpeg.writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f).convertedToFormat (juce::Image::RGB), os);
        }
        return 0;
    }

    if (argc > 2 && juce::String (argv[2]) == "still")
    {
        // The same moment three times, a twentieth of a second apart, to check which way things turn.
        TapeMachine machine;
        machine.setSize (896, 566);
        machine.setView (1.0f, { Layout::machine.x, Layout::machine.y });
        machine.matchScreen();
        for (int i = 0; i < 30; ++i) machine.advance (0.1f, true, 0.0f);
        for (int i = 0; i < 3; ++i)
        {
            machine.advance (0.05f, true, 0.0f);
            machine.render();
            writePng (machine.createComponentSnapshot (machine.getLocalBounds(), true, 1.0f), outDir.getChildFile ("still-" + juce::String (i) + ".png"));
        }
        return 0;
    }

    int failures = 0;
    auto check = [&] (bool ok, const juce::String& what) { std::cout << (ok ? "PASS " : "FAIL ") << what << std::endl; if (! ok) ++failures; };

    const int sec = 48000, half = sec / 2;
    const auto song = music (sec * 4);

    // ---- Zero is clean -------------------------------------------------------
    {
        const auto out = run ({}, song);
        double worst = 0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = lastLatency; i < song.getNumSamples(); ++i)
                worst = juce::jmax (worst, (double) std::abs (out.getSample (ch, i) - song.getSample (ch, i - lastLatency)));
        check (worst < 1e-6, "all knobs at zero: output is the input (worst difference " + juce::String (worst, 9) + "), delay " + juce::String (lastLatency) + " samples, reported to the host");

        const auto a = run ({ 0.0011f, 0, 0.0011f, 0, 0.0011f }, song);
        double d = 0;
        for (int i = lastLatency; i < sec; ++i) d = juce::jmax (d, (double) std::abs (a.getSample (0, i) - song.getSample (0, i - lastLatency)));
        check (d < 0.02, "a knob barely up is barely audible (" + juce::String (d, 5) + ")");
    }

    // ---- Nothing under 150 Hz is saturated ------------------------------------
    for (double hz : { 40.0, 60.0, 80.0, 100.0, 1000.0 })
    {
        const auto in = sine (hz, 0.5f, sec * 2);
        const double t = thdDb (run ({ 1, 0, 0, 0, 0 }, in), hz, sec);
        const double r = hz > 500 ? -99.0 : thdDb (run ({ 1, 1, 1, 0, 1 }, in), hz, sec);
        std::cout << "     " << hz << " Hz at -6 dBFS, harmonics: Warm full " << db (t) << ", everything full " << db (r) << "\n";
        if (hz <= 80.0) check (r < -40.0, juce::String (hz) + " Hz stays clean with everything up");
        const double a = thdDb (run ({ 0, 0, 0, 0, 1 }, in), hz, sec);
        std::cout << "     " << hz << " Hz, Aggression full: " << db (a) << "\n";
        check (a < -45.0, "Aggression adds no distortion at " + juce::String (hz) + " Hz");
    }
    for (auto s : { Settings { 0.5f }, Settings { 1.0f }, Settings { 0, 0, 0.5f }, Settings { 0, 0, 1.0f }, Settings { 0, 1 } })
    {
        const auto out = run (s, sine (1000.0, 0.14f, sec * 2));
        std::cout << "     1 kHz at -17 dBFS: warm " << s.warm << " color " << s.color << " rust " << s.rust << " aggr " << s.aggression << ": distortion " << db (thdDb (out, 1000, sec))
                  << "  2nd " << db (toneDb (out, 2000, sec) - toneDb (out, 1000, sec)) << "  3rd " << db (toneDb (out, 3000, sec) - toneDb (out, 1000, sec))
                  << "  5th " << db (toneDb (out, 5000, sec) - toneDb (out, 1000, sec)) << "\n";
    }

    // ---- Wobble has no saturation ----------------------------------------------
    {
        const auto in = sine (500.0, 0.5f, sec * 4);
        const auto out = run ({ 0, 0, 0, 1 }, in);
        double p = 0;                    // energy well away from the (moving) tone
        for (double hz = 900; hz < 3000; hz += 7.3) p = juce::jmax (p, std::pow (10.0, toneDb (out, hz, sec) / 20.0));
        check (20 * std::log10 (p / 0.5) < -65.0, "Wobble full adds no harmonics (" + db (20 * std::log10 (p / 0.5)) + ")");

        for (int mode = 0; mode < 3; ++mode)
            for (float amount : { 0.25f, 0.5f, 1.0f })
            {
                const auto w = run ({ 0, 0, 0, amount, 0, mode }, sine (1000.0, 0.5f, sec * 12));
                // Pitch from zero crossings over 25 ms windows.
                double lo[2] = { 1e9, 1e9 }, hi[2] = { 0, 0 };
                for (int ch = 0; ch < 2; ++ch)
                {
                    std::vector<double> z;
                    const auto* d = w.getReadPointer (ch);
                    for (int i = sec; i < w.getNumSamples(); ++i)
                        if (d[i - 1] < 0 && d[i] >= 0) z.push_back (i - 1 + d[i - 1] / (d[i - 1] - d[i]));
                    for (size_t k = 25; k < z.size(); ++k)
                    {
                        const double f = 25.0 * sec / (z[k] - z[k - 25]);
                        lo[ch] = juce::jmin (lo[ch], f); hi[ch] = juce::jmax (hi[ch], f);
                    }
                }
                double corr = 0, e = 0;
                for (int i = sec; i < w.getNumSamples(); ++i) { const double l = w.getSample (0, i), r = w.getSample (1, i); corr += l * r; e += 0.5 * (l * l + r * r); }
                std::cout << "     Wobble " << amount << (mode == 0 ? " mono  " : mode == 1 ? " stereo" : " wide  ") << ": pitch " << juce::String (1200 * std::log2 (lo[0] / 1000), 0)
                          << " to +" << juce::String (1200 * std::log2 (hi[0] / 1000), 0) << " cents, left/right alike " << juce::String (corr / e, 3) << "\n";
                if (mode == 0) check (std::abs (corr / e - 1.0) < 1e-6, "Mono keeps both sides identical");
            }
    }

    // ---- Loudness ---------------------------------------------------------------
    {
        const double ref = rmsDb (song, 0, half);
        std::cout << "     test song " << db (ref) << " RMS\n";
        for (float v : { 0.25f, 0.5f, 0.75f, 1.0f })
        {
            const double w = rmsDb (run ({ v }, song), 0, half) - ref, r = rmsDb (run ({ 0, 0, v }, song), 0, half) - ref;
            const double a = rmsDb (run ({ 0, 0, 0, 0, v }, song), 0, half) - ref;
            const double d = rmsDb (run ({ 0, -v }, song), 0, half) - ref, b = rmsDb (run ({ 0, v }, song), 0, half) - ref;
            std::cout << "     level change at " << v << ": warm " << db (w) << ", rust " << db (r) << ", aggression " << db (a) << ", dark " << db (d) << ", bright " << db (b) << "\n";
            check (std::abs (w) < 2.0 && std::abs (r) < 2.0, "Warm and Rust hold their loudness at " + juce::String (v));
        }
    }

    // ---- Level of a single note across the range ---------------------------------
    for (auto [name, s] : { std::pair { "warm full", Settings { 1 } }, std::pair { "rust full", Settings { 0, 0, 1 } },
                            std::pair { "dark full", Settings { 0, -1 } }, std::pair { "bright full", Settings { 0, 1 } } })
    {
        std::cout << "     " << name << ", response:";
        for (double hz : { 40., 80., 150., 200., 300., 500., 1000., 3000., 6000., 10000., 15000. })
            std::cout << "  " << hz << ":" << juce::String (toneDb (run (s, sine (hz, 0.1f, sec)), hz, half) + 20.0, 1);
        std::cout << "\n";
    }

    // ---- Punch ---------------------------------------------------------------------
    {
        const auto peak = [] (const Buffer& b, int from, int n) { return juce::Decibels::gainToDecibels (b.getMagnitude (0, from, n)); };
        for (float level : { 1.0f, 0.1f })
        {
            Buffer quiet (song); quiet.applyGain (level);
            const auto out = run ({ 0, 0, 0, 0, 1 }, quiet);
            std::cout << "     Aggression full, input x" << level << ": hits " << db (peak (out, sec * 2, 2400) - peak (quiet, sec * 2, 2400))
                      << ", between hits " << db (rmsDb (out, 0, sec * 2 + 16000, 4000) - rmsDb (quiet, 0, sec * 2 + 16000, 4000)) << "\n";
        }
    }

    // ---- Smooth knobs, odd sizes, all sample rates -----------------------------------
    {
        const auto in = sine (200.0, 0.25f, sec * 2);
        TapeShtProcessor p;
        p.setPlayConfigDetails (2, 2, sec, 256);
        p.prepareToPlay (sec, 256);
        Buffer out (in);
        juce::MidiBuffer midi;
        for (int i = 0, k = 0; i < out.getNumSamples(); i += 256, ++k)
        {
            const float v = 0.5f - 0.5f * (float) std::cos (k * 0.05);
            apply (p, { v, 0, 0, 0, 0 });
            Buffer view (out.getArrayOfWritePointers(), 2, i, juce::jmin (256, out.getNumSamples() - i));
            p.processBlock (view, midi);
        }
        const double steady = worstStep (run ({ 1 }, in), half);
        std::cout << "     moving Warm: roughest step " << worstStep (out, half) << " vs held " << steady << "\n";
        check (worstStep (out, half) < 3 * steady + 0.002, "turning a knob doesn't click");
    }
    for (double fs : { 44100.0, 88200.0, 96000.0, 192000.0 })
        for (int block : { 1, 37, 1024 })
        {
            if (block == 1 && fs > 90000.0) continue;
            check (finite (run ({ 1, 1, 1, 1, 1, 2 }, music ((int) fs / 2, fs), fs, block)), "stable at " + juce::String (fs) + " Hz, blocks of " + juce::String (block));
        }
    {
        Buffer silence (2, sec * 2); silence.clear();
        check (rmsDb (run ({ 1, 1, 1, 1, 1, 2 }, silence), 0, sec) < -140.0, "silence in, silence out (no hiss)");
    }
    {
        TapeShtProcessor p, q;
        apply (p, { 0.3f, -0.4f, 0.5f, 0.6f, 0.7f, 2 });
        juce::MemoryBlock saved;
        p.getStateInformation (saved);
        q.setStateInformation (saved.getData(), (int) saved.getSize());
        bool same = true;
        for (int i = 0; i < p.getParameters().size(); ++i) same = same && std::abs (p.getParameters()[i]->getValue() - q.getParameters()[i]->getValue()) < 1e-4f;
        check (same, "settings are saved with the song");
    }

    // ---- Presets -------------------------------------------------------------------------
    for (int i = 0; i < numFactoryPresets; ++i)
    {
        TapeShtProcessor p, q;
        p.setCurrentProgram (i);
        const auto& f = factoryPresets[i];
        const auto out = run ({ f.warm, f.color, f.rust, f.wobble, f.aggression, f.mode }, song);
        juce::MemoryBlock saved;
        p.getStateInformation (saved);
        q.setStateInformation (saved.getData(), (int) saved.getSize());
        const double level = rmsDb (out, 0, half) - rmsDb (song, 0, half);
        check (! p.presetIsModified() && q.getCurrentProgram() == i && ! q.presetIsModified() && std::abs (level) < 3.0,
               juce::String ("preset ") + f.name + " (" + f.use + "), level change " + db (level));
        writeWav (out, outDir.getChildFile ("preset-" + juce::String (i) + ".wav"));
    }

    // ---- CPU ---------------------------------------------------------------------------
    for (auto [name, s] : { std::pair { "all at zero", Settings {} }, std::pair { "warm only", Settings { 1 } }, std::pair { "everything full", Settings { 1, 1, 1, 1, 1, 2 } } })
    {
        const auto t0 = juce::Time::getHighResolutionTicks();
        run (s, music (sec * 10), 48000.0, 256);
        const auto t1 = juce::Time::getHighResolutionTicks();
        music (sec * 10);
        const auto t2 = juce::Time::getHighResolutionTicks();
        const double load = (juce::Time::highResolutionTicksToSeconds (t1 - t0) - juce::Time::highResolutionTicksToSeconds (t2 - t1)) / 10.0 * 100.0;
        std::cout << "     sound CPU, " << name << ": " << juce::String (load, 2) << "% of one core\n";
        check (load < 25.0, juce::String ("CPU ") + name);
    }

    // ---- Sound examples ------------------------------------------------------------------
    writeWav (song, outDir.getChildFile ("0-dry.wav"));
    writeWav (run ({ 0.7f }, song), outDir.getChildFile ("1-warm.wav"));
    writeWav (run ({ 0, 0, 0.7f }, song), outDir.getChildFile ("2-rust.wav"));
    writeWav (run ({ 0, 0, 0, 0.7f }, song), outDir.getChildFile ("3-wobble.wav"));
    writeWav (run ({ 0, 0, 0, 0, 0.8f }, song), outDir.getChildFile ("4-aggression.wav"));

    // ---- Pictures ------------------------------------------------------------------------
    {
        TapeShtProcessor p;
        TapeShtEditor editor (p);
        auto shoot = [&] (const char* name, const Settings& s, int width, float screenScale = 1.0f)
        {
            apply (p, s);
            editor.setSize (width, juce::roundToInt ((float) width * Layout::viewH / Layout::viewW));
            editor.createComponentSnapshot (editor.getLocalBounds(), true, screenScale);     // learns the screen's scale
            editor.matchScreen();
            editor.getMachine().matchScreen();
            editor.refresh();
            writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, screenScale), outDir.getChildFile (name));
        };
        auto& reels = editor.getMachine();
        shoot ("ui-zero.png", {}, (int) Layout::viewW);
        for (int i = 0; i < 20; ++i) reels.advance (0.033f, true, 0);
        reels.render();
        shoot ("ui-some.png", { 0.35f, -0.5f, 0.6f, 0.25f, 0.3f, 0 }, (int) Layout::viewW);
        for (int i = 0; i < 9; ++i) reels.advance (0.033f, true, 0);
        reels.render();
        shoot ("ui-full.png", { 1, 1, 1, 1, 1, 2 }, (int) Layout::viewW);
        shoot ("ui-small.png", { 0.7f, 0.4f, 0.5f, 0.6f, 0.5f, 1 }, 880);
        shoot ("ui-retina.png", { 0.35f, -0.5f, 0.6f, 0.25f, 0.3f, 0 }, (int) Layout::viewW, 2.0f);
        p.setCurrentProgram (6);
        shoot ("ui-dark.png", { 0.45f, -1.0f, 0.28f, 0.48f, 0, 1 }, (int) Layout::viewW);

        // How much work the moving tape is, on a plain and on a sharp (Retina) screen.
        for (const auto& [name, width, screenScale] : { std::tuple { "largest window", (int) Layout::viewW, 1.0f },
                                                        std::tuple { "usual window, Retina", 880, 2.0f },
                                                        std::tuple { "largest window, Retina", (int) Layout::viewW, 2.0f } })
        {
            editor.setSize (width, juce::roundToInt ((float) width * Layout::viewH / Layout::viewW));
            editor.createComponentSnapshot (editor.getLocalBounds(), true, screenScale);
            reels.matchScreen();
            const auto timed = [] (int times, auto&& work)
            {
                const auto start = juce::Time::getHighResolutionTicks();
                for (int i = 0; i < times; ++i) work();
                return juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) / times;
            };
            const double render = timed (200, [&] { reels.advance (0.033f, true, 0.5f); reels.render(); });
            juce::Image screen (juce::Image::ARGB, juce::roundToInt ((float) editor.getWidth() * screenScale),
                                juce::roundToInt ((float) editor.getHeight() * screenScale), true, juce::SoftwareImageType());
            const double paint = timed (60, [&]
            {
                juce::Graphics g (screen);
                g.addTransform (juce::AffineTransform::scale (screenScale));
                g.setOrigin (reels.getPosition());
                g.reduceClipRegion (reels.getMovingArea());
                reels.paint (g);
            });
            float v = 0.0f;
            const double knob = timed (30, [&] { v = v > 0.5f ? 0.2f : 0.8f; apply (p, { v }); editor.matchScreen(); editor.refresh(); });
            std::cout << "     " << name << ": tape " << juce::String (render * 1000, 2) << " ms to turn + " << juce::String (paint * 1000, 2)
                      << " ms to draw = " << juce::String ((render + paint) * 3000, 1) << "% of one core; a knob move takes "
                      << juce::String (knob * 1000, 2) << " ms\n";
        }

        apply (p, {});
        editor.refresh();
        for (int i = 0; i < 300; ++i) reels.advance (0.033f, false, 0);
        check (! reels.advance (0.033f, false, 0), "reels come to rest and stop drawing when the song stops");
    }

    std::cout << (failures == 0 ? "ALL PASSED" : juce::String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
