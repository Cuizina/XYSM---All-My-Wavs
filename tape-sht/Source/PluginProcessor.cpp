#include "PluginProcessor.h"
#include "PluginEditor.h"

TapeShtProcessor::TapeShtProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TapeSht", createLayout())
{
    warmParam       = apvts.getRawParameterValue (ParamIDs::warm);
    colorParam      = apvts.getRawParameterValue (ParamIDs::color);
    rustParam       = apvts.getRawParameterValue (ParamIDs::rust);
    wobbleParam     = apvts.getRawParameterValue (ParamIDs::wobble);
    wobbleModeParam = apvts.getRawParameterValue (ParamIDs::wobbleMode);
    aggressionParam = apvts.getRawParameterValue (ParamIDs::aggression);
}

juce::AudioProcessorValueTreeState::ParameterLayout TapeShtProcessor::createLayout()
{
    auto percent = juce::AudioParameterFloatAttributes()
                       .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; })
                       .withValueFromStringFunction ([] (const juce::String& s) { return juce::jlimit (0.0f, 1.0f, s.retainCharacters ("0123456789.").getFloatValue() / 100.0f); });

    auto tilt = juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([] (float v, int)
                    {
                        const int p = juce::roundToInt (v * 100.0f);
                        return p == 0 ? juce::String ("Neutral") : (p < 0 ? "Dark " : "Bright ") + juce::String (std::abs (p)) + "%";
                    })
                    .withValueFromStringFunction ([] (const juce::String& s)
                    {
                        const float v = s.retainCharacters ("0123456789.").getFloatValue() / 100.0f;
                        const bool dark = s.containsIgnoreCase ("dark") || s.trimStart().startsWithChar ('-');
                        return juce::jlimit (-1.0f, 1.0f, dark ? -v : v);
                    });

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto addKnob = [&layout] (const char* id, const char* name, float low, const juce::AudioParameterFloatAttributes& text)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
                                                                 juce::NormalisableRange<float> (low, 1.0f), 0.0f, text));
    };
    addKnob (ParamIDs::warm,       "Warm",       0.0f,  percent);
    addKnob (ParamIDs::color,      "Color",      -1.0f, tilt);
    addKnob (ParamIDs::rust,       "Rust",       0.0f,  percent);
    addKnob (ParamIDs::wobble,     "Wobble",     0.0f,  percent);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ParamIDs::wobbleMode, 1 }, "Wobble Mode",
                                                              juce::StringArray { "Mono", "Stereo", "Wide" }, 1));
    addKnob (ParamIDs::aggression, "Aggression", 0.0f,  percent);
    return layout;
}

bool TapeShtProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out == juce::AudioChannelSet::stereo())
        return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();

    return out == juce::AudioChannelSet::mono() && in == juce::AudioChannelSet::mono();
}

void TapeShtProcessor::readParameters()
{
    const float color = colorParam->load();

    punch.setAmount (aggressionParam->load());
    saturation.setAmounts ({ warmParam->load(), rustParam->load(), std::abs (color) });
    tone.setAmount (color, warmParam->load());
    wobble.setAmount (wobbleParam->load());
    // On a mono track there is only one side, so nothing can drift apart.
    wobble.setMode (getTotalNumOutputChannels() < 2 ? (int) Wobble::mono : juce::roundToInt (wobbleModeParam->load()));
}

void TapeShtProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedBlockSize = juce::jmax (1, samplesPerBlock);
    work.setSize (2, preparedBlockSize);

    readParameters();
    punch.prepare (sampleRate);
    saturation.prepare (sampleRate, preparedBlockSize);
    readParameters();
    saturation.snapToTarget();
    tone.prepare (sampleRate);
    wobble.prepare (sampleRate);
    setLatencySamples (saturation.getLatencySamples() + Wobble::latency);
}

void TapeShtProcessor::reset()
{
    punch.reset();
    saturation.reset();
    tone.reset();
    wobble.reset();
}

void TapeShtProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    bool playing = true;                     // hosts that don't say: reels follow the audio
    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
            playing = position->getIsPlaying();
    songPlaying.store (playing, std::memory_order_relaxed);
    blockCount.fetch_add (1, std::memory_order_relaxed);

    const int numSamples = buffer.getNumSamples();
    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    readParameters();

    // Hosts can occasionally send a bigger block than promised: go in chunks.
    for (int start = 0; start < numSamples; start += preparedBlockSize)
    {
        const int n = juce::jmin (preparedBlockSize, numSamples - start);
        float* chans[2] = { work.getWritePointer (0), work.getWritePointer (1) };

        // Always work in stereo internally.
        work.copyFrom (0, 0, buffer, 0, start, n);
        work.copyFrom (1, 0, buffer, numIn > 1 ? 1 : 0, start, n);

        punch.process (chans[0], chans[1], n);
        saturation.process (work, n);
        tone.process (chans, n);
        wobble.process (chans, n);

        for (int ch = 0; ch < juce::jmin (2, numOut); ++ch)
            buffer.copyFrom (ch, start, work, ch, 0, n);
    }

    for (int ch = 2; ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);
}

void TapeShtProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, numFactoryPresets))
        return;

    currentPreset = index;
    const auto& p = factoryPresets[index];
    const std::pair<const char*, float> values[] = { { ParamIDs::warm, p.warm }, { ParamIDs::color, p.color },
                                                     { ParamIDs::rust, p.rust }, { ParamIDs::wobble, p.wobble },
                                                     { ParamIDs::aggression, p.aggression },
                                                     { ParamIDs::wobbleMode, (float) p.mode } };
    for (const auto& [id, value] : values)
        if (auto* param = apvts.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (value));
            param->endChangeGesture();
        }
}

const juce::String TapeShtProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, numFactoryPresets) ? juce::String (factoryPresets[index].name) : juce::String();
}

bool TapeShtProcessor::presetIsModified() const
{
    const auto& p = factoryPresets[juce::jlimit (0, numFactoryPresets - 1, currentPreset.load())];
    auto differs = [] (const std::atomic<float>* now, float then) { return std::abs (now->load() - then) > 0.005f; };
    return differs (warmParam, p.warm) || differs (colorParam, p.color) || differs (rustParam, p.rust)
        || differs (wobbleParam, p.wobble) || differs (aggressionParam, p.aggression) || differs (wobbleModeParam, (float) p.mode);
}

void TapeShtProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void TapeShtProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = juce::jlimit (0, numFactoryPresets - 1, (int) apvts.state.getProperty ("preset", 0));
        }
}

juce::AudioProcessorEditor* TapeShtProcessor::createEditor()
{
    return new TapeShtEditor (*this);
}

#ifndef TAPE_SHT_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TapeShtProcessor();
}
#endif
