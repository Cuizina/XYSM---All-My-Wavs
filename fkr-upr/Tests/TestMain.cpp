// Offline checks for Fkr Upr: runs audio through the processor and renders
// pictures of the interface. Build with -DFKR_UPR_TESTS=ON.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;

    juce::AudioBuffer<float> makeTestSignal (int numSamples)
    {
        // A wide-ish chord with some noise, peaking around -12 dBFS.
        juce::AudioBuffer<float> b (2, numSamples);
        juce::Random rng (42);
        const double freqs[] = { 110.0, 164.8, 220.0, 277.2, 329.6 };
        for (int n = 0; n < numSamples; ++n)
        {
            double l = 0, r = 0;
            for (int k = 0; k < 5; ++k)
            {
                const double ph = juce::MathConstants<double>::twoPi * freqs[k] * n / sampleRate;
                l += std::sin (ph) + 0.3 * std::sin (3 * ph);
                r += std::sin (ph * 1.002 + k) + 0.3 * std::sin (3 * ph + k);
            }
            const float noise = (rng.nextFloat() - 0.5f) * 0.02f;
            b.setSample (0, n, (float) (l * 0.035) + noise);
            b.setSample (1, n, (float) (r * 0.035) - noise);
        }
        return b;
    }

    juce::AudioBuffer<float> run (float layers, float drive, float width, const juce::AudioBuffer<float>& input)
    {
        FkrUprProcessor p;
        p.setPlayConfigDetails (2, 2, sampleRate, blockSize);
        p.prepareToPlay (sampleRate, blockSize);
        *p.apvts.getRawParameterValue (ParamIDs::layers) = layers;
        *p.apvts.getRawParameterValue (ParamIDs::drive) = drive;
        *p.apvts.getRawParameterValue (ParamIDs::width) = width;

        juce::AudioBuffer<float> out (input);
        juce::MidiBuffer midi;
        for (int start = 0; start < out.getNumSamples(); start += blockSize)
        {
            const int n = juce::jmin (blockSize, out.getNumSamples() - start);
            juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, start, n);
            p.processBlock (view, midi);
        }
        return out;
    }

    double rmsDb (const juce::AudioBuffer<float>& b, int ch, int from)
    {
        double sum = 0;
        for (int n = from; n < b.getNumSamples(); ++n) sum += (double) b.getSample (ch, n) * b.getSample (ch, n);
        return juce::Decibels::gainToDecibels (std::sqrt (sum / (b.getNumSamples() - from)), -200.0);
    }

    bool allFinite (const juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int n = 0; n < b.getNumSamples(); ++n)
                if (! std::isfinite (b.getSample (ch, n))) return false;
        return true;
    }

    double monoDiffDb (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from)
    {
        double diff = 0, ref = 0;
        for (int n = from; n < a.getNumSamples(); ++n)
        {
            const double ma = a.getSample (0, n) + a.getSample (1, n);
            const double mb = b.getSample (0, n) + b.getSample (1, n);
            diff += (ma - mb) * (ma - mb);
            ref  += mb * mb;
        }
        return 10.0 * std::log10 ((diff + 1e-30) / (ref + 1e-30));
    }

    double sideDb (const juce::AudioBuffer<float>& b, int from)
    {
        double s = 0;
        for (int n = from; n < b.getNumSamples(); ++n)
        {
            const double d = 0.5 * (b.getSample (0, n) - b.getSample (1, n));
            s += d * d;
        }
        return 10.0 * std::log10 (s / (b.getNumSamples() - from) + 1e-30);
    }

    void writeWav (const juce::AudioBuffer<float>& b, const juce::File& f)
    {
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
        auto writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sampleRate)
                                                   .withNumChannels (2).withBitsPerSample (24));
        if (writer) writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir = argc > 1 ? juce::File (juce::String (argv[1])) : juce::File::getCurrentWorkingDirectory();
    outDir.createDirectory();
    int failures = 0;
    auto check = [&] (bool ok, const juce::String& what) { std::cout << (ok ? "PASS " : "FAIL ") << what << "\n"; if (! ok) ++failures; };

    const int len = (int) sampleRate * 3;
    const int settle = (int) sampleRate / 2;
    const auto input = makeTestSignal (len);
    const double inDb = rmsDb (input, 0, settle);
    std::cout << "input RMS " << inDb << " dB\n";

    // All at zero: should be (nearly) the input, give or take the tiny filter delay.
    const auto zero = run (0, 0, 0, input);
    check (allFinite (zero), "all zero finite");
    check (std::abs (rmsDb (zero, 0, settle) - inDb) < 0.2, "all zero keeps level (" + juce::String (rmsDb (zero, 0, settle) - inDb, 2) + " dB)");

    for (float v : { 0.25f, 0.5f, 0.75f, 1.0f })
    {
        const auto l = run (v, 0, 0, input);
        const auto d = run (0, v, 0, input);
        const auto w = run (0, 0, v, input);
        check (allFinite (l) && allFinite (d) && allFinite (w), "finite at " + juce::String (v));
        std::cout << "  v=" << v
                  << "  layers " << juce::String (rmsDb (l, 0, settle) - inDb, 2) << " dB"
                  << "  drive "  << juce::String (rmsDb (d, 0, settle) - inDb, 2) << " dB"
                  << "  width side " << juce::String (sideDb (w, settle) - sideDb (zero, settle), 2) << " dB"
                  << "  width level " << juce::String (rmsDb (w, 0, settle) - inDb, 2) << " dB\n";
        check (monoDiffDb (w, zero, settle) < -100.0, "width is mono-safe at " + juce::String (v));
        const double driveChange = rmsDb (d, 0, settle) - inDb;
        check (std::abs (driveChange - 1.0 * v) < 0.5, "drive output rises about " + juce::String (1.0 * v, 2) + " dB at " + juce::String (v));

    }

    // Layers at full turns the lows down about 2 dB (low shelf at 625 Hz).
    {
        juce::AudioBuffer<float> sine (2, len);
        for (int n = 0; n < len; ++n)
        {
            const float x = 0.1f * (float) std::sin (juce::MathConstants<double>::twoPi * 60.0 * n / sampleRate);
            sine.setSample (0, n, x); sine.setSample (1, n, x);
        }
        const auto out = run (1, 0, 0, sine);
        const double change = rmsDb (out, 0, settle) - rmsDb (sine, 0, settle);
        std::cout << "  layers full at 60 Hz: " << juce::String (change, 2) << " dB\n";
        // copies make up for the lower dry level, so this is roughly shelf -2 dB + output trim -1.5 dB
        check (change < -3.5 && change > -5.0, "layers turns the bass down");
    }

    // Hot input should not blow up.
    {
        auto hot = input;
        hot.applyGain (6.0f);
        const auto out = run (1, 1, 1, hot);
        float peak = out.getMagnitude (0, out.getNumSamples());
        check (allFinite (out) && peak < 4.0f, "hot input, all full (peak " + juce::String (peak, 2) + ")");
    }

    writeWav (input, outDir.getChildFile ("in.wav"));
    writeWav (run (1, 0, 0, input), outDir.getChildFile ("layers.wav"));
    writeWav (run (0, 1, 0, input), outDir.getChildFile ("drive.wav"));
    writeWav (run (0, 0, 1, input), outDir.getChildFile ("width.wav"));

    // Pictures of the face at a few settings.
    {
        FkrUprProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* editor = dynamic_cast<FkrUprEditor*> (ed.get());
        const float states[][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 0 }, { 0, 1, 1 }, { 1, 1, 1 }, { 0.5f, 0.3f, 0.8f } };
        const char* names[] = { "off", "layers", "drive", "width", "layers-drive", "drive-width", "all", "mixed" };
        for (int s = 0; s < 8; ++s)
        {
            *p.apvts.getRawParameterValue (ParamIDs::layers) = states[s][0];
            *p.apvts.getRawParameterValue (ParamIDs::drive)  = states[s][1];
            *p.apvts.getRawParameterValue (ParamIDs::width)  = states[s][2];
            editor->renderArtwork (states[s]);
            editor->setSize (1402, 1122);
            auto img = editor->createComponentSnapshot (editor->getLocalBounds());
            juce::PNGImageFormat png;
            auto f = outDir.getChildFile (juce::String ("ui-") + names[s] + ".png");
            f.deleteFile();
            if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
        }
    }

    // Presets set the knobs, and come back after saving and loading.
    {
        FkrUprProcessor p;
        p.setCurrentProgram (6);
        const auto& wg = factoryPresets[6];
        check (std::abs (p.apvts.getRawParameterValue (ParamIDs::drive)->load() - wg.drive) < 0.001f
                   && ! p.presetIsModified(), "preset sets knobs");
        juce::MemoryBlock state;
        p.getStateInformation (state);
        FkrUprProcessor q;
        q.setStateInformation (state.getData(), (int) state.getSize());
        check (q.getCurrentProgram() == 6 && std::abs (q.apvts.getRawParameterValue (ParamIDs::width)->load() - wg.width) < 0.001f,
               "preset survives save and load");

        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* editor = dynamic_cast<FkrUprEditor*> (ed.get());
        const float v[3] = { wg.layers, wg.drive, wg.width };
        editor->renderArtwork (v);
        editor->setSize (1402, 1122);
        auto img = editor->createComponentSnapshot (editor->getLocalBounds());
        juce::PNGImageFormat png;
        auto f = outDir.getChildFile ("ui-preset.png");
        f.deleteFile();
        if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
    }

    std::cout << (failures == 0 ? "ALL PASSED" : juce::String (failures) + " FAILED") << "\n";
    return failures == 0 ? 0 : 1;
}
