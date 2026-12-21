#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Layers.h"
#include "dsp/Drive.h"
#include "dsp/Width.h"

namespace ParamIDs
{
    inline constexpr const char* layers = "layers";
    inline constexpr const char* drive  = "drive";
    inline constexpr const char* width  = "width";
}

struct FactoryPreset
{
    const char* name;
    float layers, drive, width;
};

// Starting points. Shown in the bar at the top and in the host's preset menu.
inline constexpr FactoryPreset factoryPresets[] = {
    { "Init",           0.00f, 0.00f, 0.00f },
    { "Subtle Thick",   0.30f, 0.15f, 0.20f },
    { "Choir Stack",    0.80f, 0.00f, 0.40f },
    { "Dirty Vocal",    0.30f, 0.55f, 0.25f },
    { "Warm Glue",      0.00f, 0.35f, 0.10f },
    { "Big Wide",       0.20f, 0.00f, 0.85f },
    { "Wide Gritty",    0.45f, 0.70f, 0.75f },
    { "Fully Fkd Up",   1.00f, 1.00f, 1.00f },
};
inline constexpr int numFactoryPresets = (int) (sizeof (factoryPresets) / sizeof (factoryPresets[0]));

class FkrUprProcessor : public juce::AudioProcessor
{
public:
    FkrUprProcessor();
    ~FkrUprProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Fkr Upr"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return numFactoryPresets; }
    int getCurrentProgram() override { return currentPreset.load(); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;

    // True when the knobs no longer match the chosen preset.
    bool presetIsModified() const;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static float outputTrimFor (float layersAmount, float driveAmount);

    std::atomic<float>* layersParam = nullptr;
    std::atomic<float>* driveParam  = nullptr;
    std::atomic<float>* widthParam  = nullptr;

    std::atomic<int> currentPreset { 0 };

    juce::AudioBuffer<float> work;
    int preparedBlockSize = 512;
    Layers layers;
    Drive drive;
    Width width;
    juce::SmoothedValue<float> outputTrimDb;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FkrUprProcessor)
};
