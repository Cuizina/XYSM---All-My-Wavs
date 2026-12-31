#include "PluginProcessor.h"
#include "PluginEditor.h"

MakeLouderProcessor::MakeLouderProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MakeLouder", createLayout())
{
    using namespace ParamIDs;
    const char* ids[] = { inflate, inflateStyle, clipGain, clipCeiling, clipStyle, limitGain, limitCeiling, limitStyle,
                          inflateOn, clipOn, limitOn, clipFirst, difference, input, protect, output, oversampling };
    for (int i = 0; i < 17; ++i) values[i] = apvts.getRawParameterValue (ids[i]);
    apvts.addParameterListener (oversampling, this);
}

MakeLouderProcessor::~MakeLouderProcessor() { apvts.removeParameterListener (ParamIDs::oversampling, this); }

void MakeLouderProcessor::parameterChanged (const juce::String&, float choice) { if (prepared) setLatencySamples (engine.latencyOf (juce::jlimit (0, 3, juce::roundToInt (choice)))); }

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
    // "Bypass at same loudness" was taken out in 1.3.1. Nothing reads it, so a song saved with it on plays normally.
    // It stays in the list so that Logic, which goes by position, keeps automation on the right control.
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Not Used", false, juce::AudioParameterBoolAttributes().withAutomatable (false)));
    button (difference,   "Hear The Difference", false);
    button (protect,      "Clip Protect 808", false);
    // Down only, so nothing goes back over Limit's ceiling. Version 2 keeps older songs' automation in place.
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { output, 2 }, "Output Gain", juce::NormalisableRange<float> (-18, 0, 0.01f), s.output, decibels));
    // Not for automation, because it changes the delay. Songs from before 1.4.0 are always 8x: see setStateInformation.
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { oversampling, 3 }, "Oversampling", juce::StringArray { "Off", "4x", "8x", "16x" }, s.oversampling,
                                                              juce::AudioParameterChoiceAttributes().withAutomatable (false)));
    return layout;
}

Settings MakeLouderProcessor::readSettings() const
{
    float v[17]; for (int i = 0; i < 17; ++i) v[i] = values[i]->load (std::memory_order_relaxed);
    auto on = [&v] (int i) { return v[i] > 0.5f; };
    return { v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], on (8), on (9), on (10), on (11), on (12), v[13], on (14), v[15], juce::jlimit (0, 3, juce::roundToInt (v[16])) };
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
    prepared = true; setLatencySamples (engine.getLatency());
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
    momentary = engine.outMeter.momentary; shortTerm = engine.outMeter.shortTerm; whole = engine.outMeter.whole; peak = engine.peakSeen;
}

void MakeLouderProcessor::usePreset (int which)
{
    const auto& p = presets[which];
    auto set = [this] (const char* id, float v)
    {
        auto* q = apvts.getParameter (id);
        q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture();
    };
    using namespace ParamIDs;
    for (auto* id : { inflate, clipGain, limitGain }) set (id, 0);          // first, so nothing jumps up in level
    set (inflateStyle, p.thick); set (clipStyle, p.hard); set (limitStyle, p.punchy);
    set (inflateOn, p.inflateOn); set (clipOn, p.clipOn); set (limitOn, p.limitOn); set (protect, p.protect);
    preset = which;
}

bool MakeLouderProcessor::presetChanged() const
{
    const int which = preset;
    if (which < 0) return false;
    const auto& p = presets[which]; const auto s = readSettings();
    auto far = [] (float a, float b) { return std::abs (a - b) > 0.005f; };
    return s.inflateOn != p.inflateOn || s.clipOn != p.clipOn || s.limitOn != p.limitOn || s.protect != p.protect
        || far (s.inflateStyle, p.thick) || far (s.clipStyle, p.hard) || far (s.limitStyle, p.punchy);
}

void MakeLouderProcessor::getStateInformation (juce::MemoryBlock& data)
{
    if (auto xml = apvts.copyState().createXml())
    {
        for (int i = 0; i < 3; ++i) { xml->setAttribute ("width" + juce::String (i), width[i].load()); xml->setAttribute ("stretch" + juce::String (i), stretch[i].load()); xml->setAttribute ("folded" + juce::String (i), folded[i].load()); }
        xml->setAttribute ("preset", preset.load());
        copyXmlToBinary (*xml, data);
    }
}

void MakeLouderProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            float w[3], sum = 0; bool fits = true;
            for (int i = 0; i < 3; ++i)
            {
                w[i] = (float) xml->getDoubleAttribute ("width" + juce::String (i), panelsWidth / 3); sum += w[i];
                folded[i] = xml->getBoolAttribute ("folded" + juce::String (i)); xml->removeAttribute ("folded" + juce::String (i));
                fits = fits && w[i] >= least (i) - 1;
                stretch[i] = juce::jlimit (1.0f, longest, (float) xml->getDoubleAttribute ("stretch" + juce::String (i), 1));
                xml->removeAttribute ("width" + juce::String (i)); xml->removeAttribute ("stretch" + juce::String (i));
                xml->removeAttribute ("zoom" + juce::String (i));        // up to 1.3.1, a zoom in height
            }
            preset = juce::jlimit (-1, presetCount - 1, xml->getIntAttribute ("preset", -1)); xml->removeAttribute ("preset");
            fits = fits && std::abs (sum - panelsWidth) < 1;
            for (int i = 0; i < 3; ++i) width[i] = fits ? w[i] : panelsWidth / 3;
            if (xml->getChildByAttribute ("id", ParamIDs::oversampling) == nullptr)      // up to 1.3.2 it was always 8x, so that song stays as it was
            { auto* was = xml->createNewChildElement ("PARAM"); was->setAttribute ("id", ParamIDs::oversampling); was->setAttribute ("value", 2); }
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
        }
}

juce::AudioProcessorEditor* MakeLouderProcessor::createEditor() { return new MakeLouderEditor (*this); }

#ifndef MAKE_LOUDER_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MakeLouderProcessor(); }
#endif
