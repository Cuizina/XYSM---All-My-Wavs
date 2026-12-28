#include "PluginProcessor.h"
#include "PluginEditor.h"

ReliantProcessor::ReliantProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)) {}

bool ReliantProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet() && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
}

void ReliantProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() == 0) return;
    meter.listen (buffer.getReadPointer (0), buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : nullptr, buffer.getNumSamples());
}

void ReliantProcessor::getStateInformation (juce::MemoryBlock& data)
{
    juce::XmlElement xml ("ReliantMeter");
    xml.setAttribute ("view", view.load()); xml.setAttribute ("width", windowWidth.load());
    copyXmlToBinary (xml, data);
}

void ReliantProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName ("ReliantMeter"))
        {
            view = juce::jlimit (0, 2, xml->getIntAttribute ("view"));
            windowWidth = juce::jlimit (ReliantEditor::narrowest, ReliantEditor::widest, xml->getIntAttribute ("width", 1200));
        }
}

juce::AudioProcessorEditor* ReliantProcessor::createEditor() { return new ReliantEditor (*this); }

#ifndef RELIANT_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ReliantProcessor(); }
#endif
