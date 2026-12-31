#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Engine.h"

namespace ParamIDs
{
    inline constexpr const char *input = "input", *lift = "lift", *liftOn = "liftOn", *ceiling = "ceiling",
        *hard = "hard", *limitOn = "limitOn", *output = "output", *push = "limitGain";
}

class LowkeyProcessor : public juce::AudioProcessor
{
public:
    LowkeyProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "The Lowkey Louderer"; }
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

    // For the window. The peak starts over when asked to, and each time the song starts.
    void restartPeak() { restart = true; }
    float takeLevel() { return level.exchange (0); }        // the highest since the last time
    template <typename Take> void readColumns (Take&& take)
    {
        const auto scope = fifo.read (fifo.getNumReady());
        for (int i = 0; i < scope.blockSize1; ++i) take (columns[(size_t) (scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i) take (columns[(size_t) (scope.startIndex2 + i)]);
    }
    std::atomic<float> louder { 0 }, peak { 0 };

    // How the window is set up, for Lift and Limit: panel widths, how far each wave is stretched sideways, and which
    // graphs are put away. Saved with the song. A graph that is put away can lose all its width.
    static constexpr float usual[2] = { 440, 448 }, panelsWidth = usual[0] + usual[1], narrowest = 300, longest = 4;
    std::atomic<float> width[2] = { usual[0], usual[1] }, stretch[2] = { 1, 1 };
    std::atomic<bool> folded[2] = { false, false };
    float least (int which) const { return folded[which] ? 0.0f : narrowest; }

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    Settings readSettings() const;

    std::atomic<float>* values[8] = {};
    Engine engine;
    bool wasPlaying = false;
    std::atomic<bool> restart { false };
    std::atomic<float> level { 0 };
    juce::AbstractFifo fifo { 4096 };
    std::array<Column, 4096> columns;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowkeyProcessor)
};
