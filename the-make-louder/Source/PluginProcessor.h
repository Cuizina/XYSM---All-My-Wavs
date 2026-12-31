#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Engine.h"
#include "Presets.h"

namespace ParamIDs
{
    inline constexpr const char *inflate = "inflate", *inflateStyle = "inflateStyle", *inflateOn = "inflateOn",
        *clipGain = "clipGain", *clipCeiling = "clipCeiling", *clipStyle = "clipStyle", *clipOn = "clipOn",
        *limitGain = "limitGain", *limitCeiling = "limitCeiling", *limitStyle = "limitStyle", *limitOn = "limitOn",
        *clipFirst = "clipFirst", *input = "input", *output = "output", *difference = "difference",
        *protect = "protect808", *oversampling = "oversampling";
}

class MakeLouderProcessor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener
{
public:
    MakeLouderProcessor();
    ~MakeLouderProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "The Make 'Er Louderer"; }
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

    // For the window. Loudness starts over when asked to, and each time the song starts.
    void restartLoudness() { restart = true; }
    template <typename Take> void readColumns (Take&& take)
    {
        const auto scope = fifo.read (fifo.getNumReady());
        for (int i = 0; i < scope.blockSize1; ++i) take (columns[(size_t) (scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i) take (columns[(size_t) (scope.startIndex2 + i)]);
    }
    std::atomic<float> momentary { Loudness::silence }, shortTerm { Loudness::silence }, whole { Loudness::silence }, peak { 0 };

    // How the window is set up: panel widths and how far each wave is stretched sideways, and which graphs are
    // put away, for Inflate, Clip and Limit. Saved with the song. A graph that is put away can lose all its width.
    static constexpr float panelsWidth = 1080, narrowest = 262;
    static constexpr float longest = 4;
    std::atomic<float> width[3] = { 360, 360, 360 }, stretch[3] = { 1, 1, 1 };
    std::atomic<bool> folded[3] = { false, false, false };
    float least (int which) const { return folded[which] ? 0.0f : narrowest; }

    // The preset last picked, or -1. Saved with the song. Moving anything it sets, other than the amounts, counts as a change.
    void usePreset (int);
    bool presetChanged() const;
    std::atomic<int> preset { -1 };

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    Settings readSettings() const;
    void parameterChanged (const juce::String&, float) override;       // oversampling, which changes the delay

    std::atomic<float>* values[17] = {};
    Engine engine;
    int preparedBlock = 512;
    bool prepared = false;
    bool wasPlaying = false;
    std::atomic<bool> restart { false };
    juce::AbstractFifo fifo { 4096 };
    std::array<Column, 4096> columns;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MakeLouderProcessor)
};
