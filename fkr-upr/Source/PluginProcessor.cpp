#include "PluginProcessor.h"
#include "PluginEditor.h"

FkrUprProcessor::FkrUprProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "FkrUpr", createLayout())
{
    layersParam = apvts.getRawParameterValue (ParamIDs::layers);
    driveParam  = apvts.getRawParameterValue (ParamIDs::drive);
    widthParam  = apvts.getRawParameterValue (ParamIDs::width);
}

juce::AudioProcessorValueTreeState::ParameterLayout FkrUprProcessor::createLayout()
{
    auto percent = juce::AudioParameterFloatAttributes()
                       .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; })
                       .withValueFromStringFunction ([] (const juce::String& s) { return juce::jlimit (0.0f, 1.0f, s.retainCharacters ("0123456789.").getFloatValue() / 100.0f); });

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ParamIDs::layers, 1 }, "Layers",
                                                             juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, percent));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ParamIDs::drive, 1 }, "Drive",
                                                             juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, percent));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ParamIDs::width, 1 }, "Width",
                                                             juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, percent));
    return layout;
}

// Level change each knob adds by the time it is all the way up (Tommy's settings):
// Layers -1.5 dB, Drive +1 dB, Width none.
float FkrUprProcessor::outputTrimFor (float layersAmount, float driveAmount)
{
    return -1.5f * layersAmount + 1.0f * driveAmount;
}

bool FkrUprProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out == juce::AudioChannelSet::stereo())
        return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();

    if (out == juce::AudioChannelSet::mono())
        return in == juce::AudioChannelSet::mono();

    return false;
}

void FkrUprProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedBlockSize = juce::jmax (1, samplesPerBlock);
    work.setSize (2, preparedBlockSize);
    layers.prepare (sampleRate);
    drive.prepare (sampleRate, samplesPerBlock);
    width.prepare (sampleRate);
    outputTrimDb.reset (sampleRate, 0.05);
    outputTrimDb.setCurrentAndTargetValue (outputTrimFor (layersParam->load(), driveParam->load()));
    setLatencySamples (drive.getLatencySamples());
}

void FkrUprProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0)
        return;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();

    if (work.getNumSamples() < numSamples)
        work.setSize (2, numSamples, false, false, true);

    // Always work in stereo internally.
    work.copyFrom (0, 0, buffer, 0, 0, numSamples);
    work.copyFrom (1, 0, buffer, numIn > 1 ? 1 : 0, 0, numSamples);

    layers.setAmount (layersParam->load());
    // Tommy's call: full Drive = 60% of the original strength.
    drive.setAmount  (0.6f * driveParam->load());
    width.setAmount  (widthParam->load());

    outputTrimDb.setTargetValue (outputTrimFor (layersParam->load(), driveParam->load()));

    // Hosts can occasionally send a bigger block than promised: go in chunks.
    for (int start = 0; start < numSamples; start += preparedBlockSize)
    {
        const int n = juce::jmin (preparedBlockSize, numSamples - start);
        float* chans[2] = { work.getWritePointer (0) + start, work.getWritePointer (1) + start };

        layers.process (chans[0], chans[1], n);
        juce::AudioBuffer<float> view (chans, 2, n);
        drive.process (view, n);
        width.process (chans[0], chans[1], n);

        for (int i = 0; i < n; ++i)
        {
            const float g = juce::Decibels::decibelsToGain (outputTrimDb.getNextValue());
            chans[0][i] *= g;
            chans[1][i] *= g;
        }
    }

    if (numOut >= 2)
    {
        buffer.copyFrom (0, 0, work, 0, 0, numSamples);
        buffer.copyFrom (1, 0, work, 1, 0, numSamples);
    }
    else
    {
        buffer.copyFrom (0, 0, work, 0, 0, numSamples);
        buffer.addFrom  (0, 0, work, 1, 0, numSamples);
        buffer.applyGain (0, 0, numSamples, 0.5f);
    }

    for (int ch = 2; ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);
}

void FkrUprProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, numFactoryPresets))
        return;

    currentPreset = index;
    const auto& p = factoryPresets[index];
    const std::pair<const char*, float> values[] = { { ParamIDs::layers, p.layers },
                                                     { ParamIDs::drive,  p.drive },
                                                     { ParamIDs::width,  p.width } };
    for (const auto& [id, value] : values)
        if (auto* param = apvts.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (value));
            param->endChangeGesture();
        }
}

const juce::String FkrUprProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, numFactoryPresets) ? juce::String (factoryPresets[index].name) : juce::String();
}

bool FkrUprProcessor::presetIsModified() const
{
    const auto& p = factoryPresets[juce::jlimit (0, numFactoryPresets - 1, currentPreset.load())];
    return std::abs (layersParam->load() - p.layers) > 0.005f
        || std::abs (driveParam->load()  - p.drive)  > 0.005f
        || std::abs (widthParam->load()  - p.width)  > 0.005f;
}

void FkrUprProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void FkrUprProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = juce::jlimit (0, numFactoryPresets - 1, (int) apvts.state.getProperty ("preset", 0));
        }
}

juce::AudioProcessorEditor* FkrUprProcessor::createEditor()
{
    return new FkrUprEditor (*this);
}

#ifndef FKR_UPR_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FkrUprProcessor();
}
#endif
