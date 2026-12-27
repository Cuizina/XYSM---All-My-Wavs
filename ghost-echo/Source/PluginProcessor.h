#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Echo.h"
#include "dsp/Presence.h"
#include "dsp/Reverb.h"
#include "dsp/Sidechain.h"
#include "dsp/Widener.h"

namespace ParamIDs
{
    inline constexpr const char* dry      = "dry";
    inline constexpr const char* wet      = "wet";
    inline constexpr const char* rhythm   = "rhythm";
    inline constexpr const char* feedback = "feedback";
    inline constexpr const char* color    = "color";
    inline constexpr const char* colorBypass = "colorBypass";
    inline constexpr const char* widener  = "widener";
    inline constexpr const char* reverb   = "reverb";
    inline constexpr const char* presence = "presence";
    inline constexpr const char* sidechain = "sidechain";
    inline constexpr const char* formant  = "formant";
}

// Echo times. "beats" are quarter notes. Songs and automation remember the place in this
// list, so never reorder it; the order people see is rhythmOrder.
struct Rhythm
{
    const char* name;       // in the list and in the host
    const char* shortName;  // in the box
    double beats;
};

inline constexpr Rhythm rhythms[] = {
    { "1/16",         "1/16",   0.25 },
    { "1/8 triplet",  "1/8 T",  1.0 / 3.0 },
    { "1/16 dotted",  "1/16 D", 0.375 },
    { "1/8",          "1/8",    0.5 },
    { "1/4 triplet",  "1/4 T",  2.0 / 3.0 },
    { "1/8 dotted",   "1/8 D",  0.75 },
    { "1/4",          "1/4",    1.0 },
    { "1/2 triplet",  "1/2 T",  4.0 / 3.0 },
    { "1/4 dotted",   "1/4 D",  1.5 },
    { "1/2",          "1/2",    2.0 },
    { "1/1 triplet",  "1/1 T",  8.0 / 3.0 },
    { "1/2 dotted",   "1/2 D",  3.0 },
    { "1/1",          "1/1",    4.0 },
};
inline constexpr int numRhythms = (int) (sizeof (rhythms) / sizeof (rhythms[0]));

// The menu, grouped by note: straight, dotted, triplet.
inline constexpr int rhythmOrder[numRhythms] = { 0, 2,   3, 5, 1,   6, 8, 4,   9, 11, 7,   12, 10 };

struct FactoryPreset
{
    const char* name;
    const char* use;
    int rhythm;             // place in the rhythms list
    float dry, wet, feedback, color, widener, reverb, presence;
};

// The first one is the plain starting point; the other eight are the presets.
// Sidechain and Color Bypass are off in all of them, and Formant is in the middle.
inline constexpr FactoryPreset factoryPresets[] = {
    { "Fresh Ghost",    "clean start",         6, 1.0f, 0.35f, 0.35f,  0.00f, 0.00f, 0.00f, 0.00f },
    { "Lead Haunt",     "lead vocals",         6, 1.0f, 0.24f, 0.32f, -0.45f, 0.25f, 0.20f, 0.45f },
    { "Whisper Slap",   "tight vocal slap",    0, 1.0f, 0.30f, 0.05f, -0.30f, 0.30f, 0.10f, 0.40f },
    { "Ad-Lib Spirit",  "ad-libs and throws",  9, 1.0f, 0.42f, 0.55f, -0.35f, 0.65f, 0.45f, 0.40f },
    { "Dotted Demon",   "guitars and plucks",  5, 1.0f, 0.34f, 0.45f, -0.20f, 0.40f, 0.15f, 0.30f },
    { "Phantom Phone",  "thin and bright",     3, 1.0f, 0.35f, 0.40f,  1.00f, 0.15f, 0.10f, 0.35f },
    { "Wide Awake",     "mono synths and keys", 5, 1.0f, 0.38f, 0.38f, -0.10f, 0.95f, 0.25f, 0.20f },
    { "Dark Basement",  "dub echoes",          8, 1.0f, 0.45f, 0.72f, -0.80f, 0.35f, 0.30f, 0.65f },
    { "Afterlife",      "ambient wash",        9, 0.9f, 0.55f, 0.65f, -0.35f, 0.80f, 0.90f, 0.25f },
};
inline constexpr int numFactoryPresets = (int) (sizeof (factoryPresets) / sizeof (factoryPresets[0]));

class GhostEchoProcessor : public juce::AudioProcessor
{
public:
    GhostEchoProcessor();
    ~GhostEchoProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Ghost Echo"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override { return numFactoryPresets; }
    int getCurrentProgram() override { return currentPreset.load(); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    // True when the controls no longer match the chosen preset.
    bool presetIsModified() const;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void readParameters();
    float get (const std::atomic<float>* p) const { return p->load (std::memory_order_relaxed); }

    std::atomic<float> *dry, *wet, *rhythm, *feedback, *color, *colorBypass, *widener, *reverb, *presence, *sidechain, *formant;
    std::atomic<int> currentPreset { 0 };

    double tempo = 120.0;
    int preparedBlockSize = 512;
    juce::AudioBuffer<float> work;      // the echoes, always stereo
    Smooth dryLevel, wetLevel;
    Echo echo;
    Presence presenceStage;
    Widener widenerStage;
    Reverb reverbStage;
    Sidechain sidechainStage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostEchoProcessor)
};
