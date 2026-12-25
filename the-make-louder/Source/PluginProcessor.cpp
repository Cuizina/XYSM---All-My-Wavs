#include "PluginProcessor.h"
#include "PluginEditor.h"

MakeLouderProcessor::MakeLouderProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MakeLouder", createLayout())
{
    using namespace ParamIDs;
    const char* ids[] = { inflate, inflateStyle, clipGain, clipCeiling, clipStyle, limitGain, limitCeiling, limitStyle,
                          inflateOn, clipOn, limitOn, clipFirst, bypass, difference, input, protect };
    for (int i = 0; i < 16; ++i) values[i] = apvts.getRawParameterValue (ids[i]);
}

juce::AudioProcessorValueTreeState::ParameterLayout MakeLouderProcessor::createLayout()
{
    using namespace ParamIDs;
    auto percent = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; })
        .withValueFromStringFunction ([] (const juce::String& s) { return juce::jlimit (0.0f, 1.0f, s.retainCharacters ("0123456789.").getFloatValue() / 100.0f); });
    auto decibels = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })
        .withValueFromStringFunction ([] (const juce::String& s) { return s.retainCharacters ("-0123456789.").getFloatValue(); });

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto number = [&] (const char* id, const char* name, float low, float high, float step, float start, const juce::AudioParameterFloatAttributes& text)
    { layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (low, high, step), start, text)); };
    auto button = [&] (const char* id, const char* name, bool start)
    { layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, start)); };

    const Settings s;
    number (input,        "Input Gain", -18, 18, 0.01f, s.input, decibels);
    number (inflate,      "Inflate Amount",  0, 1, 0, s.inflate, percent);
    number (inflateStyle, "Inflate Clean to Thick", 0, 1, 0, s.inflateStyle, percent);
    button (inflateOn,    "Inflate On", true);
    number (clipGain,     "Clip Gain", 0, 12, 0.01f, s.clipGain, decibels);
    number (clipCeiling,  "Clip Ceiling", -12, 0, 0.01f, s.clipCeiling, decibels);
    number (clipStyle,    "Clip Soft to Hard", 0, 1, 0, s.clipStyle, percent);
    button (clipOn,       "Clip On", true);
    number (limitGain,    "Limit Gain", 0, 12, 0.01f, s.limitGain, decibels);
    number (limitCeiling, "Limit Ceiling", -12, 0, 0.01f, s.limitCeiling, decibels);
    number (limitStyle,   "Limit Smooth to Punchy", 0, 1, 0, s.limitStyle, percent);
    button (limitOn,      "Limit On", true);
    button (clipFirst,    "Clip Before Inflate", false);
    button (bypass,       "Bypass At Same Loudness", false);
    button (difference,   "Hear The Difference", false);
    button (protect,      "Clip Protect 808", false);
    return layout;
}

Settings MakeLouderProcessor::readSettings() const
{
    float v[16]; for (int i = 0; i < 16; ++i) v[i] = values[i]->load (std::memory_order_relaxed);
    auto on = [&v] (int i) { return v[i] > 0.5f; };
    return { v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], on (8), on (9), on (10), on (11), on (12), on (13), v[14], on (15) };
}

bool MakeLouderProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet() && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
}

void MakeLouderProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedBlock = juce::jmax (1, samplesPerBlock);
    engine.set (readSettings());
    engine.prepare (sampleRate, preparedBlock, juce::jlimit (1, 2, getTotalNumOutputChannels()));
    setLatencySamples (engine.getLatency());
}

void MakeLouderProcessor::reset() { engine.set (readSettings()); engine.reset(); }

void MakeLouderProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    bool playing = wasPlaying;
    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
            playing = position->getIsPlaying();
    if (restart.exchange (false) || (playing && ! wasPlaying)) { engine.outMeter.restartWhole(); engine.peakSeen = 0; }
    wasPlaying = playing;

    engine.set (readSettings());
    const int n = buffer.getNumSamples(), channels = juce::jmin (2, buffer.getNumChannels());
    for (int start = 0; start < n; start += preparedBlock)      // hosts may send more than promised
    {
        float* data[2] = { buffer.getWritePointer (0, start), channels > 1 ? buffer.getWritePointer (1, start) : nullptr };
        engine.process (data, juce::jmin (preparedBlock, n - start), [this] (const Column& c)
        {
            const auto scope = fifo.write (1);
            if (scope.blockSize1 > 0) columns[(size_t) scope.startIndex1] = c;
        });
    }
    momentary = engine.outMeter.momentary; shortTerm = engine.outMeter.shortTerm; whole = engine.outMeter.whole; peak = engine.peakSeen; gained = engine.gained();
}

void MakeLouderProcessor::getStateInformation (juce::MemoryBlock& data)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, data);
}

void MakeLouderProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* MakeLouderProcessor::createEditor() { return new MakeLouderEditor (*this); }

#ifndef MAKE_LOUDER_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MakeLouderProcessor(); }
#endif
