#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Engine.h"
#include "Presets.h"

namespace ParamIDs
{
    inline constexpr const char *input = "input", *mix = "mix", *output = "output", *difference = "difference";
    // Every band has its own set: "1freq", "2freq" and so on.
    inline constexpr const char *used = "used", *on = "on", *freq = "freq", *range = "range", *width = "width", *threshold = "threshold",
        *autoThreshold = "autoThreshold", *attack = "attack", *autoAttack = "autoAttack", *release = "release", *autoRelease = "autoRelease",
        *mode = "mode", *channel = "channel", *kind = "kind", *sharp = "sharp", *gain = "gain";
    inline constexpr const char* each[] = { used, on, freq, range, width, threshold, autoThreshold, attack, autoAttack, release, autoRelease, mode, channel, kind, sharp, gain };
    inline constexpr int eachCount = (int) std::size (each);
    inline juce::String idOf (int which, const char* id) { return juce::String (which + 1) + id; }
}

class CleanerProcessor : public juce::AudioProcessor
{
public:
    CleanerProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "The Make 'Er Cleanerer"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    BandSettings band (int which) const;
    juce::RangedAudioParameter& param (int which, const char* id) const { return *apvts.getParameter (ParamIDs::idOf (which, id)); }
    void put (int which, const char* id, float value);         // one change, as if made by hand
    void usePreset (int);
    bool presetChanged() const;                                 // bands moved since the preset was picked
    std::atomic<int> preset { startPreset };
    std::atomic<int> zoom { 0 };            // how close the graph is: 0 shows +12 to -24, 1 half of that, 2 a quarter

    void listen() { wantsListen = true; }
    std::atomic<bool> listening { true };
    std::atomic<float> progress { 0 };

    // What the bands are doing, for the window.
    struct Live { std::atomic<float> level { -90 }, change { 0 }, bell { 0 }, threshold { -24 }, attack { 20 }, release { 150 }; };
    std::array<Live, bandCount> live;
    std::array<std::atomic<float>, Spectral::points> cut {};    // the spectral cuts of all bands together, in dB
    std::atomic<int> beats { 0 };                               // blocks played, so the window knows when the sound has stopped

    // The sound that leaves, mono, for the picture behind the bands.
    template <typename Take> void readSound (Take&& take)
    {
        const auto scope = fifo.read (fifo.getNumReady());
        for (int i = 0; i < scope.blockSize1; ++i) take (sound[(size_t) (scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i) take (sound[(size_t) (scope.startIndex2 + i)]);
    }

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    Settings readSettings() const;
    void shareHeard();

    std::atomic<float>* values[4] = {};
    std::atomic<float>* bandValues[bandCount][ParamIDs::eachCount] = {};
    Engine engine;
    std::atomic<bool> wantsListen { false };

    // What it heard goes to the song file and comes back from it through these.
    std::array<std::atomic<float>, 3 * Heard::points> heard {};
    std::atomic<float> heardAt { -100 };
    std::atomic<bool> hasHeard { false }, restore { false };

    juce::AbstractFifo fifo { 16384 };
    std::array<float, 16384> sound {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CleanerProcessor)
};
