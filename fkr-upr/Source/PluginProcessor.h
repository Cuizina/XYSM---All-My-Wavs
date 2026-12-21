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

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    std::atomic<float>* layersParam = nullptr;
    std::atomic<float>* driveParam  = nullptr;
    std::atomic<float>* widthParam  = nullptr;

    juce::AudioBuffer<float> work;
    int preparedBlockSize = 512;
    Layers layers;
    Drive drive;
    Width width;
    juce::SmoothedValue<float> outputTrimDb;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FkrUprProcessor)
};
