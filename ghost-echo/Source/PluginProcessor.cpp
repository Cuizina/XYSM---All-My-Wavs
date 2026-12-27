#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Secret.h"

namespace
{
    // Hosts list every parameter by name, so this one keeps its name to itself until it's found.
    struct HiddenParameter : juce::AudioParameterFloat
    {
        using AudioParameterFloat::AudioParameterFloat;
        juce::String getName (int length) const override { return Secret::isFound() ? AudioParameterFloat::getName (length) : juce::String ("???"); }
    };
}

GhostEchoProcessor::GhostEchoProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GhostEcho", createLayout())
{
    dry      = apvts.getRawParameterValue (ParamIDs::dry);
    wet      = apvts.getRawParameterValue (ParamIDs::wet);
    rhythm   = apvts.getRawParameterValue (ParamIDs::rhythm);
    feedback = apvts.getRawParameterValue (ParamIDs::feedback);
    color    = apvts.getRawParameterValue (ParamIDs::color);
    colorBypass = apvts.getRawParameterValue (ParamIDs::colorBypass);
    widener  = apvts.getRawParameterValue (ParamIDs::widener);
    reverb   = apvts.getRawParameterValue (ParamIDs::reverb);
    presence = apvts.getRawParameterValue (ParamIDs::presence);
    sidechain = apvts.getRawParameterValue (ParamIDs::sidechain);
    formant = apvts.getRawParameterValue (ParamIDs::formant);
}

juce::AudioProcessorValueTreeState::ParameterLayout GhostEchoProcessor::createLayout()
{
    auto percent = juce::AudioParameterFloatAttributes()
                       .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; })
                       .withValueFromStringFunction ([] (const juce::String& s) { return juce::jlimit (0.0f, 1.0f, s.retainCharacters ("0123456789.").getFloatValue() / 100.0f); });

    auto tilt = juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([] (float v, int)
                    {
                        const int p = juce::roundToInt (v * 100.0f);
                        return p == 0 ? juce::String ("Middle") : (p < 0 ? "Dark " : "Bright ") + juce::String (std::abs (p)) + "%";
                    })
                    .withValueFromStringFunction ([] (const juce::String& s)
                    {
                        const float v = s.retainCharacters ("0123456789.").getFloatValue() / 100.0f;
                        const bool isDark = s.containsIgnoreCase ("dark") || s.trimStart().startsWithChar ('-');
                        return juce::jlimit (-1.0f, 1.0f, isDark ? -v : v);
                    });

    const auto& start = factoryPresets[0];
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto add = [&layout] (const char* id, const char* name, float low, float value, const juce::AudioParameterFloatAttributes& text)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
                                                                 juce::NormalisableRange<float> (low, 1.0f), value, text));
    };

    juce::StringArray names;
    for (const auto& r : rhythms) names.add (r.name);

    add (ParamIDs::dry, "Dry", 0.0f, start.dry, percent);
    add (ParamIDs::wet, "Wet", 0.0f, start.wet, percent);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ParamIDs::rhythm, 1 }, "Rhythm", names, start.rhythm));
    add (ParamIDs::feedback, "Feedback", 0.0f,  start.feedback, percent);
    add (ParamIDs::color,    "Color",    -1.0f, start.color,    tilt);
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ParamIDs::colorBypass, 1 }, "Color Bypass", false));
    add (ParamIDs::widener,  "Widen",    0.0f,  start.widener,  percent);
    add (ParamIDs::reverb,   "Reverb",   0.0f,  start.reverb,   percent);
    add (ParamIDs::presence, "Presence", 0.0f,  start.presence, percent);

    auto offOrPercent = percent.withStringFromValueFunction ([] (float v, int)
    {
        const int p = juce::roundToInt (v * 100.0f);
        return p == 0 ? juce::String ("Off") : juce::String (p) + "%";
    });
    add (ParamIDs::sidechain, "Sidechain", 0.0f, 0.0f, offOrPercent);

    auto body = juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([] (float v, int)
                    {
                        const int p = juce::roundToInt (v * 100.0f);
                        return p == 0 ? juce::String ("Normal") : (p < 0 ? "Deeper " : "Smaller ") + juce::String (std::abs (p)) + "%";
                    })
                    .withValueFromStringFunction ([] (const juce::String& s)
                    {
                        const float v = s.retainCharacters ("0123456789.").getFloatValue() / 100.0f;
                        const bool isDeep = s.containsIgnoreCase ("deep") || s.trimStart().startsWithChar ('-');
                        return juce::jlimit (-1.0f, 1.0f, isDeep ? -v : v);
                    });
    layout.add (std::make_unique<HiddenParameter> (juce::ParameterID { ParamIDs::formant, 1 }, "Formant",
                                                   juce::NormalisableRange<float> (-1.0f, 1.0f), 0.0f, body));
    return layout;
}

bool GhostEchoProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out == juce::AudioChannelSet::stereo())
        return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();

    return out == juce::AudioChannelSet::mono() && in == juce::AudioChannelSet::mono();
}

void GhostEchoProcessor::readParameters()
{
    const auto& r = rhythms[juce::jlimit (0, numRhythms - 1, juce::roundToInt (get (rhythm)))];
    echo.setTime (r.beats * 60.0 / tempo);
    echo.setFeedback (get (feedback));
    echo.setFormant (get (formant));
    echo.setColor (get (color), get (colorBypass) > 0.5f);
    presenceStage.setAmount (get (presence));
    widenerStage.setAmount (get (widener));
    reverbStage.setAmount (get (reverb));
    sidechainStage.setAmount (get (sidechain));
    dryLevel.target = get (dry);
    wetLevel.target = get (wet);
}

void GhostEchoProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedBlockSize = juce::jmax (1, samplesPerBlock);
    work.setSize (2, preparedBlockSize);

    echo.prepare (sampleRate);
    presenceStage.prepare (sampleRate);
    widenerStage.prepare (sampleRate);
    reverbStage.prepare (sampleRate);
    sidechainStage.prepare (sampleRate);
    dryLevel.prepare (sampleRate);
    wetLevel.prepare (sampleRate);
    reset();
}

void GhostEchoProcessor::reset()
{
    readParameters();
    echo.reset();
    presenceStage.reset();
    widenerStage.reset();
    reverbStage.reset();
    sidechainStage.reset();
    dryLevel.snap();
    wetLevel.snap();
}

void GhostEchoProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
            if (auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 1.0)
                tempo = *bpm;

    const int numSamples = buffer.getNumSamples();
    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    readParameters();

    // Hosts can occasionally send a bigger block than promised: go in chunks.
    for (int start = 0; start < numSamples; start += preparedBlockSize)
    {
        const int n = juce::jmin (preparedBlockSize, numSamples - start);
        float* echoes[2] = { work.getWritePointer (0), work.getWritePointer (1) };
        work.copyFrom (0, 0, buffer, 0, start, n);
        work.copyFrom (1, 0, buffer, numIn > 1 ? 1 : 0, start, n);

        echo.process (echoes, n);
        presenceStage.process (echoes, n);
        widenerStage.process (echoes, n);
        reverbStage.process (echoes, n);

        float* left = buffer.getWritePointer (0, start);
        if (numOut > 1)
        {
            float* right = buffer.getWritePointer (1, start);
            if (numIn < 2)
                juce::FloatVectorOperations::copy (right, left, n);
            for (int i = 0; i < n; ++i)
            {
                const float d = dryLevel.next(), w = wetLevel.next() * sidechainStage.next (left[i], right[i]);
                left[i]  = d * left[i]  + w * echoes[0][i];
                right[i] = d * right[i] + w * echoes[1][i];
            }
        }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                const float w = wetLevel.next() * sidechainStage.next (left[i], left[i]);
                left[i] = dryLevel.next() * left[i] + w * 0.5f * (echoes[0][i] + echoes[1][i]);
            }
        }
    }

    for (int ch = 2; ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);
}

void GhostEchoProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, numFactoryPresets))
        return;

    currentPreset = index;
    const auto& p = factoryPresets[index];
    const std::pair<const char*, float> values[] = {
        { ParamIDs::rhythm, (float) p.rhythm }, { ParamIDs::dry, p.dry }, { ParamIDs::wet, p.wet }, { ParamIDs::feedback, p.feedback },
        { ParamIDs::color, p.color }, { ParamIDs::colorBypass, 0.0f }, { ParamIDs::widener, p.widener }, { ParamIDs::reverb, p.reverb }, { ParamIDs::presence, p.presence }, { ParamIDs::sidechain, 0.0f }, { ParamIDs::formant, 0.0f } };
    for (const auto& [id, value] : values)
        if (auto* param = apvts.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (value));
            param->endChangeGesture();
        }
}

const juce::String GhostEchoProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, numFactoryPresets) ? juce::String (factoryPresets[index].name) : juce::String();
}

bool GhostEchoProcessor::presetIsModified() const
{
    const auto& p = factoryPresets[juce::jlimit (0, numFactoryPresets - 1, currentPreset.load())];
    auto differs = [this] (const std::atomic<float>* now, float then) { return std::abs (get (now) - then) > 0.005f; };
    return differs (rhythm, (float) p.rhythm) || differs (dry, p.dry) || differs (wet, p.wet) || differs (feedback, p.feedback)
        || differs (color, p.color) || differs (colorBypass, 0.0f) || differs (widener, p.widener) || differs (reverb, p.reverb) || differs (presence, p.presence) || differs (sidechain, 0.0f) || differs (formant, 0.0f);
}

void GhostEchoProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void GhostEchoProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = juce::jlimit (0, numFactoryPresets - 1, (int) apvts.state.getProperty ("preset", 0));
        }
}

juce::AudioProcessorEditor* GhostEchoProcessor::createEditor()
{
    return new GhostEchoEditor (*this);
}

#ifndef GHOST_ECHO_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GhostEchoProcessor();
}
#endif
