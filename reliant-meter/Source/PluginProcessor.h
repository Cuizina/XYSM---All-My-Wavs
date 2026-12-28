#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Meter.h"

// Passes the sound through untouched and measures it.
class ReliantProcessor : public juce::AudioProcessor
{
public:
    ReliantProcessor();

    void prepareToPlay (double sampleRate, int) override { meter.prepare (sampleRate, getTotalNumInputChannels()); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { processBlock (b, m); }
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Reliant Meter"; }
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

    Meter meter;
    std::atomic<int> view { 0 };            // 0 spectrum, 1 cloud, 2 wave
    std::atomic<int> windowWidth { 1200 };

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReliantProcessor)
};
