#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Punch.h"
#include "dsp/Saturation.h"
#include "dsp/Tone.h"
#include "dsp/Wobble.h"

namespace ParamIDs
{
    inline constexpr const char* warm       = "warm";
    inline constexpr const char* color      = "color";
    inline constexpr const char* rust       = "rust";
    inline constexpr const char* wobble     = "wobble";
    inline constexpr const char* wobbleMode = "wobbleMode";
    inline constexpr const char* aggression = "aggression";
}

class TapeShtProcessor : public juce::AudioProcessor
{
public:
    TapeShtProcessor();
    ~TapeShtProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Tape Sht"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // For the reels: is the song rolling, and is the host still sending audio?
    bool isSongPlaying() const { return songPlaying.load (std::memory_order_relaxed); }
    juce::uint32 getBlockCount() const { return blockCount.load (std::memory_order_relaxed); }

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void readParameters();

    std::atomic<float>* warmParam       = nullptr;
    std::atomic<float>* colorParam      = nullptr;
    std::atomic<float>* rustParam       = nullptr;
    std::atomic<float>* wobbleParam     = nullptr;
    std::atomic<float>* wobbleModeParam = nullptr;
    std::atomic<float>* aggressionParam = nullptr;

    std::atomic<bool> songPlaying { false };
    std::atomic<juce::uint32> blockCount { 0 };

    juce::AudioBuffer<float> work;
    int preparedBlockSize = 512;
    Punch punch;
    Saturation saturation;
    Tone tone;
    Wobble wobble;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeShtProcessor)
};
