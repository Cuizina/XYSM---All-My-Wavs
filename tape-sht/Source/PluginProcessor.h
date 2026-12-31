#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Punch.h"
#include "dsp/Radio.h"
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
    inline constexpr const char* aggression = "aggression";      // shown as Punch; the old id keeps old songs working
    inline constexpr const char* radioMix    = "radioMix";
    inline constexpr const char* radioFilter = "radioFilter";
}

struct FactoryPreset
{
    const char* name;
    const char* use;
    float warm, color, rust, wobble, aggression;
    int mode;            // 0 mono, 1 stereo, 2 wide
};

// The first one is the clean starting point; the other eight are the presets.
inline constexpr FactoryPreset factoryPresets[] = {
    { "No Sht",          "clean start",       0.00f,  0.00f, 0.00f, 0.00f, 0.00f, 1 },
    { "Smooth Sht",      "vocals",            0.45f,  0.18f, 0.00f, 0.00f, 0.05f, 1 },
    { "Hit Sht",         "drums",             0.30f,  0.12f, 0.12f, 0.00f, 0.60f, 1 },
    { "Fat Sht",         "bass and 808s",     0.75f, -0.15f, 0.18f, 0.00f, 0.15f, 0 },
    { "Sticky Sht",      "glue a full mix",   0.30f,  0.06f, 0.00f, 0.00f, 0.12f, 1 },
    { "Wide Azz Sht",    "guitars and synths", 0.30f, 0.22f, 0.00f, 0.38f, 0.00f, 2 },
    { "Dusty Sht",       "lo-fi keys and beats", 0.45f, -0.45f, 0.28f, 0.48f, 0.00f, 1 },
    { "Seasick Sht",     "warped and wavy",   0.35f, -0.20f, 0.08f, 0.88f, 0.00f, 2 },
    { "Dumpster Sht",    "totally trashed",   0.50f, -0.25f, 0.90f, 0.55f, 0.40f, 1 },
};
inline constexpr int numFactoryPresets = (int) (sizeof (factoryPresets) / sizeof (factoryPresets[0]));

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

    int getNumPrograms() override { return numFactoryPresets; }
    int getCurrentProgram() override { return currentPreset.load(); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;

    // True when the controls no longer match the chosen preset.
    bool presetIsModified() const;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // The hidden Radio shows once it has been found on this computer, or when the song already uses it.
    bool showsRadio() const;
    void radioWasFound() { updateHostDisplay (ChangeDetails().withParameterInfoChanged (true)); }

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
    std::atomic<float>* radioMixParam    = nullptr;
    std::atomic<float>* radioFilterParam = nullptr;

    std::atomic<int> currentPreset { 0 };
    std::atomic<bool> songPlaying { false };
    std::atomic<juce::uint32> blockCount { 0 };

    juce::AudioBuffer<float> work;
    int preparedBlockSize = 512;
    Punch punch;
    Saturation saturation;
    Tone tone;
    Wobble wobble;
    Radio radio;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeShtProcessor)
};
