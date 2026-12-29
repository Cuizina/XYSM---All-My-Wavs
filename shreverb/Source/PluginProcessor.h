#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Presets.h"
#include "dsp/Engine.h"

namespace ID
{
    inline constexpr const char* rooms[] = { "shadow", "shade", "sheen" };
    inline constexpr const char* roomNames[] = { "Shadow", "Shade", "Sheen" };
    inline juce::String of (int room, const char* what) { return juce::String (rooms[room]) + what; }
    inline constexpr const char *on = "On", *size = "Size", *color = "Color", *duck = "Duck", *move = "Move", *presence = "Presence", *mix = "Mix";
    inline constexpr const char *sheen = "sheenAmount", *drone = "sheenDrone", *duckDry = "sheenDuckDry", *duckReverbs = "sheenDuckReverbs", *dry = "dry";
}

class ShReverbProcessor : public juce::AudioProcessor
{
public:
    ShReverbProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { engine.set (read()); engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Sh'Reverb"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 25.0; }

    // Each reverb has its own presets, which a host's single list can't show. They're in the window.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Sh'Reverb"; }
    void changeProgramName (int, const juce::String&) override {}

    int presetOf (int room) const { return preset[room]; }
    static const Preset& presetNamed (int room, int which) { return which < 0 ? fresh[room] : presets[room][(size_t) which]; }
    void choosePreset (int room, int which);        // also turns that reverb on
    bool presetIsChanged (int room) const;

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void put (const juce::String& id, float value);         // as if someone turned the knob
    float value (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    static double shortest (int room) { return room == 0 ? dsp::Shadow::shortest : room == 1 ? dsp::Shade::shortest : dsp::Sheen::shortest; }
    static double longest (int room) { return room == 0 ? dsp::Shadow::longest : room == 1 ? dsp::Shade::longest : dsp::Sheen::longest; }

    juce::AudioProcessorValueTreeState apvts;
    dsp::Engine engine;
    std::atomic<int> tab { 1 };             // the reverb on screen. Shade first
    std::atomic<bool> useSide { false };    // Duck is following another track, picked in the host's side chain menu

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    static std::vector<std::pair<juce::String, float>> valuesOf (int room, int which);
    dsp::Settings read() const;

    struct Room { std::atomic<float> *on, *size, *color, *duck, *move, *presence, *mix; } room[3];
    std::atomic<float> *sheen, *drone, *duckDry, *duckReverbs, *dry;
    std::atomic<int> preset[3] { -1, -1, -1 };      // -1: as it opened
    bool follow (int samples, float sideLevel, float level);
    std::vector<float> spare; juce::AudioBuffer<float> side; double rate = 48000, sideSilent = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShReverbProcessor)
};
