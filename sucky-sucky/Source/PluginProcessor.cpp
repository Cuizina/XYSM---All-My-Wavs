#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Secret.h"

namespace
{
// Hosts list every control by name, so these keep theirs to themselves until they are found.
struct HiddenSwitch : juce::AudioParameterBool
{
    HiddenSwitch (const juce::ParameterID& id, const juce::String& name, int number) : AudioParameterBool (id, name, true), hidden (juce::String::repeatedString ("?", number)) {}
    juce::String getName (int length) const override { return Secret::isFound() ? AudioParameterBool::getName (length) : hidden; }
    const juce::String hidden;
};
}

SuckyProcessor::SuckyProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SuckySucky", createLayout())
{
    dial = apvts.getRawParameterValue (ParamIDs::suck);
    match = apvts.getRawParameterValue (ParamIDs::match);
    for (int i = 0; i < 3; ++i) parts[i] = apvts.getRawParameterValue (ParamIDs::parts[i]);
}

// Logic keeps automation by position, so new controls go at the end with a higher version, and none is ever taken out.
juce::AudioProcessorValueTreeState::ParameterLayout SuckyProcessor::createLayout()
{
    const auto percent = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100)) + "%"; })
        .withValueFromStringFunction ([] (const juce::String& s) { return s.retainCharacters ("0123456789.").getFloatValue() / 100; });
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ParamIDs::suck, 1 }, "Suck", juce::NormalisableRange<float> (0, 1), 0.0f, percent));
    const char* names[] = { "Left", "Mid", "Right" };
    for (int i = 0; i < 3; ++i) layout.add (std::make_unique<HiddenSwitch> (juce::ParameterID { ParamIDs::parts[i], 2 }, names[i], i + 1));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ParamIDs::match, 3 }, "Gain Match", false));
    return layout;
}

bool SuckyProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet() && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
}

void SuckyProcessor::readControls()
{
    engine.amount.target = dial->load();
    engine.match (match->load() > 0.5f);
    engine.choose (parts[0]->load() > 0.5f, parts[1]->load() > 0.5f, parts[2]->load() > 0.5f);
}

void SuckyProcessor::prepareToPlay (double sampleRate, int)
{
    readControls();
    engine.prepare (sampleRate, juce::jlimit (1, 2, getTotalNumOutputChannels()));
    setLatencySamples (engine.latency());
}

void SuckyProcessor::reset() { readControls(); engine.reset(); }

void SuckyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    readControls();
    if (buffer.getNumChannels() == 0) return;
    float* data[2] = { buffer.getWritePointer (0), buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr };
    engine.process (data, buffer.getNumSamples());
}

void SuckyProcessor::getStateInformation (juce::MemoryBlock& data)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, data);
}

void SuckyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* SuckyProcessor::createEditor() { return new SuckyEditor (*this); }

#ifndef SUCKY_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SuckyProcessor(); }
#endif
