#include "PluginProcessor.h"
#include "PluginEditor.h"

LowkeyProcessor::LowkeyProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LowkeyLouderer", createLayout())
{
    using namespace ParamIDs;
    const char* ids[] = { input, lift, ceiling, hard, output, liftOn, limitOn, push };
    for (int i = 0; i < 8; ++i) values[i] = apvts.getRawParameterValue (ids[i]);
}

// Logic keeps automation by position, so new controls go at the end with a higher version, and none is ever taken out.
juce::AudioProcessorValueTreeState::ParameterLayout LowkeyProcessor::createLayout()
{
    using namespace ParamIDs;
    auto percent = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; })
        .withValueFromStringFunction ([] (const juce::String& s) { return juce::jlimit (0.0f, 1.0f, s.retainCharacters ("0123456789.").getFloatValue() / 100.0f); });
    auto decibels = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })
        .withValueFromStringFunction ([] (const juce::String& s) { return s.retainCharacters ("-0123456789.").getFloatValue(); });

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto number = [&] (const char* id, const char* name, float low, float high, float step, float start, const juce::AudioParameterFloatAttributes& text, int since = 1)
    { layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, since }, name, juce::NormalisableRange<float> (low, high, step), start, text)); };
    auto button = [&] (const char* id, const char* name, bool start)
    { layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, start)); };

    const Settings s;
    number (input,   "Input Gain", -18, 18, 0.01f, s.input, decibels);
    number (lift,    "Lift Amount", 0, 12, 0.01f, s.lift, decibels);
    button (liftOn,  "Lift On", s.liftOn);
    number (ceiling, "Limit Ceiling", -12, 0, 0.01f, s.ceiling, decibels);
    number (hard,    "Soft to Hard", 0, 1, 0, s.hard, percent);
    button (limitOn, "Limit On", s.limitOn);
    number (output,  "Output Gain", -18, 0, 0.01f, s.output, decibels);      // down only, so nothing goes back over the ceiling
    number (push,    "Limit Gain", 0, 12, 0.01f, s.push, decibels, 2);
    return layout;
}

Settings LowkeyProcessor::readSettings() const
{
    float v[8]; for (int i = 0; i < 8; ++i) v[i] = values[i]->load (std::memory_order_relaxed);
    return { v[0], v[1], v[2], v[3], v[4], v[5] > 0.5f, v[6] > 0.5f, v[7] };
}

bool LowkeyProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet() && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
}

void LowkeyProcessor::prepareToPlay (double sampleRate, int)
{
    engine.set (readSettings());
    engine.prepare (sampleRate, juce::jlimit (1, 2, getTotalNumOutputChannels()));
    setLatencySamples (engine.getLatency());
}

void LowkeyProcessor::reset() { engine.set (readSettings()); engine.reset(); }

void LowkeyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    bool playing = wasPlaying;
    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
            playing = position->getIsPlaying();
    if (restart.exchange (false) || (playing && ! wasPlaying)) peak = 0;
    wasPlaying = playing;

    engine.set (readSettings());
    if (buffer.getNumChannels() == 0) return;
    float* data[2] = { buffer.getWritePointer (0), buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr };
    engine.process (data, buffer.getNumSamples(), [this] (const Column& c)
    {
        const auto scope = fifo.write (1);
        if (scope.blockSize1 > 0) columns[(size_t) scope.startIndex1] = c;
    });
    louder = engine.louder();
    level = std::max (level.load(), engine.level); peak = std::max (peak.load(), engine.level); engine.level = 0;
}

void LowkeyProcessor::getStateInformation (juce::MemoryBlock& data)
{
    if (auto xml = apvts.copyState().createXml())
    {
        for (int i = 0; i < 2; ++i) { const juce::String n (i); xml->setAttribute ("panel" + n, width[i].load()); xml->setAttribute ("stretch" + n, stretch[i].load()); xml->setAttribute ("folded" + n, folded[i].load()); }
        copyXmlToBinary (*xml, data);
    }
}

void LowkeyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            float w[2]; bool fits = true;
            for (int i = 0; i < 2; ++i)
            {
                const juce::String n (i);
                // "width" was for the panels before Limit had a slider. Those songs open with the usual widths.
                w[i] = (float) xml->getDoubleAttribute ("panel" + n, usual[i]);
                folded[i] = xml->getBoolAttribute ("folded" + n);
                stretch[i] = juce::jlimit (1.0f, longest, (float) xml->getDoubleAttribute ("stretch" + n, 1));
                fits = fits && w[i] >= least (i) - 1;
                for (auto* a : { "panel", "width", "folded", "stretch" }) xml->removeAttribute (a + n);
            }
            fits = fits && std::abs (w[0] + w[1] - panelsWidth) < 1;
            for (int i = 0; i < 2; ++i) width[i] = fits ? w[i] : usual[i];
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
        }
}

juce::AudioProcessorEditor* LowkeyProcessor::createEditor() { return new LowkeyEditor (*this); }

#ifndef LOWKEY_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LowkeyProcessor(); }
#endif
