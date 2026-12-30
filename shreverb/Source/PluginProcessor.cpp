#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Secret.h"

namespace
{
// Hosts list every parameter by name, so the hidden ones keep theirs to themselves until they're found. They work either way.
template <typename Kind> struct Hidden : Kind
{
    template <typename... Rest> Hidden (int number, Rest&&... rest) : Kind (std::forward<Rest> (rest)...), which (number) {}
    juce::String getName (int length) const override { return Secret::isFound() ? Kind::getName (length) : "??? " + juce::String (which); }
    const int which;
};
}

ShReverbProcessor::ShReverbProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ShReverb", layout())
{
    const auto raw = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    for (int i = 0; i < 3; ++i)
        room[i] = { raw (ID::of (i, ID::on)), raw (ID::of (i, ID::size)), raw (ID::of (i, ID::color)), raw (ID::of (i, ID::duck)), raw (ID::of (i, ID::move)), raw (ID::of (i, ID::presence)), raw (ID::of (i, ID::mix)), raw (ID::of (i, ID::delay)), raw (ID::of (i, ID::width)), raw (ID::of (i, ID::lowCut)), raw (ID::of (i, ID::highCut)) };
    sheen = raw (ID::sheen); drone = raw (ID::drone); duckDry = raw (ID::duckDry); duckReverbs = raw (ID::duckReverbs); dry = raw (ID::dry);
}

juce::AudioProcessorValueTreeState::ParameterLayout ShReverbProcessor::layout()
{
    using Float = juce::AudioParameterFloat; using Bool = juce::AudioParameterBool; using Text = juce::AudioParameterFloatAttributes;
    const auto number = [] (const juce::String& s) { return s.retainCharacters ("0123456789.").getFloatValue(); };
    const auto percent = Text().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100)) + "%"; })
                               .withValueFromStringFunction ([number] (const juce::String& s) { return juce::jlimit (0.0f, 1.0f, number (s) / 100); });
    const auto time = Text().withStringFromValueFunction ([] (float v, int) { return v < 0.9995f ? juce::String (juce::roundToInt (v * 1000)) + " ms" : juce::String (v, 1) + " s"; })
                            .withValueFromStringFunction ([number] (const juce::String& s) { return s.containsIgnoreCase ("ms") ? number (s) / 1000 : number (s); });
    const auto tint = Text().withStringFromValueFunction ([] (float v, int) { const int p = juce::roundToInt (v * 200 - 100); return p == 0 ? juce::String ("Neutral") : (p < 0 ? "Cold " : "Warm ") + juce::String (std::abs (p)) + "%"; })
                            .withValueFromStringFunction ([number] (const juce::String& s) { const float v = number (s) / 200; return juce::jlimit (0.0f, 1.0f, s.containsIgnoreCase ("cold") || s.trimStart().startsWithChar ('-') ? 0.5f - v : 0.5f + v); });

    juce::AudioProcessorValueTreeState::ParameterLayout all;
    const auto id = [] (const juce::String& s) { return juce::ParameterID { s, 1 }; };
    for (int i = 0; i < 3; ++i)
    {
        const auto& r = fresh[i]; const juce::String name (ID::roomNames[i]); const auto lo = (float) shortest (i), hi = (float) longest (i);
        const juce::NormalisableRange<float> seconds (lo, hi, [] (float a, float b, float t) { return a * std::pow (b / a, t); }, [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); });
        all.add (std::make_unique<Bool>  (id (ID::of (i, ID::on)), name + " On", i == 1));
        all.add (std::make_unique<Float> (id (ID::of (i, ID::size)), name + " Size", seconds, r.seconds, time));
        const auto add = [&] (const char* what, const juce::String& called, float start, const Text& text) { all.add (std::make_unique<Float> (id (ID::of (i, what)), name + " " + called, juce::NormalisableRange<float> (0, 1), start, text)); };
        add (ID::color, "Color", r.color, tint); add (ID::duck, "Duck", r.duck, percent); add (ID::move, "Move", r.move, percent); add (ID::presence, "Presence", r.presence, percent); add (ID::mix, "Mix", r.mix, percent);
    }
    all.add (std::make_unique<Float> (id (ID::sheen), "Sheen Amount", juce::NormalisableRange<float> (0, 1), fresh[2].sheen, percent));
    all.add (std::make_unique<Hidden<Bool>> (1, id (ID::drone), "Sheen Drone", false));
    all.add (std::make_unique<Bool> (id (ID::duckDry), "Sheen Ducks Under Dry", true));
    all.add (std::make_unique<Bool> (id (ID::duckReverbs), "Sheen Ducks Under Reverbs", fresh[2].duckReverbs));
    all.add (std::make_unique<Bool> (id (ID::dry), "Dry On", true));
    const auto wait = Text().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 1000)) + " ms"; }).withValueFromStringFunction ([number] (const juce::String& s) { return number (s) / 1000; });
    for (int i = 0; i < 3; ++i)         // new in 1.2
    {
        const juce::String name (ID::roomNames[i]); juce::NormalisableRange<float> times (0, dsp::longestWait); times.setSkewForCentre (0.1f);
        all.add (std::make_unique<Float> (juce::ParameterID { ID::of (i, ID::delay), 2 }, name + " Delay", times, fresh[i].delay, wait));
        all.add (std::make_unique<Float> (juce::ParameterID { ID::of (i, ID::width), 2 }, name + " Width", juce::NormalisableRange<float> (0, 1), fresh[i].width, percent));
    }
    for (int i = 0; i < 3; ++i)         // new in 1.4
    {
        const auto hertz = [number] (float off) { return Text().withStringFromValueFunction ([off] (float v, int) { return std::abs (v / off - 1) < 0.002f ? juce::String ("Off") : v < 999.5f ? juce::String (juce::roundToInt (v)) + " Hz" : juce::String (v / 1000, 1) + " kHz"; })
                                                               .withValueFromStringFunction ([number, off] (const juce::String& s) { return s.containsIgnoreCase ("off") ? off : number (s) * (s.containsIgnoreCase ("k") ? 1000.0f : 1.0f); }); };
        const auto even = [] (float lo, float hi) { return juce::NormalisableRange<float> (lo, hi, [] (float a, float b, float t) { return a * std::pow (b / a, t); }, [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); }); };
        const juce::String name (ID::roomNames[i]);
        all.add (std::make_unique<Hidden<Float>> (2 * i + 2, juce::ParameterID { ID::of (i, ID::lowCut), 3 }, name + " Low Cut", even (dsp::lowCutOff, dsp::lowCutMost), dsp::lowCutOff, hertz (dsp::lowCutOff)));
        all.add (std::make_unique<Hidden<Float>> (2 * i + 3, juce::ParameterID { ID::of (i, ID::highCut), 3 }, name + " High Cut", even (dsp::highCutMost, dsp::highCutOff), dsp::highCutOff, hertz (dsp::highCutOff)));
    }
    return all;
}

dsp::Settings ShReverbProcessor::read() const
{
    dsp::Settings s;
    for (int i = 0; i < 3; ++i) { const auto& r = room[i]; s.room[i] = { *r.on > 0.5f, (double) *r.size, *r.color, *r.duck, *r.move, *r.presence, *r.mix, *r.delay, *r.width, *r.lowCut, *r.highCut }; }
    s.sheen = *sheen; s.drone = *drone > 0.5f; s.duckDry = *duckDry > 0.5f; s.duckReverbs = *duckReverbs > 0.5f; s.dry = *dry > 0.5f;
    return s;
}

bool ShReverbProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet(), mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (out == stereo && (in == stereo || in == mono)) || (out == mono && in == mono);
}

void ShReverbProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    spare.assign ((size_t) juce::jmax (1, samplesPerBlock), 0.0f);
    engine.set (read()); engine.prepare (sampleRate);
}

void ShReverbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), ins = getMainBusNumInputChannels(), outs = getMainBusNumOutputChannels();
    if (n == 0 || buffer.getNumChannels() == 0) return;
    engine.set (read());
    float* l = buffer.getWritePointer (0);
    if (outs > 1 && buffer.getNumChannels() > 1)
    {
        float* r = buffer.getWritePointer (1);
        if (ins < 2) juce::FloatVectorOperations::copy (r, l, n);
        engine.process (l, r, n);
    }
    else
        for (int at = 0; at < n; at += (int) spare.size())          // one channel: both sides of the reverbs, folded together
        {
            const int m = juce::jmin ((int) spare.size(), n - at);
            juce::FloatVectorOperations::copy (spare.data(), l + at, m); engine.process (l + at, spare.data(), m);
            for (int i = 0; i < m; ++i) l[at + i] = 0.5f * (l[at + i] + spare[(size_t) i]);
        }
    for (int c = outs; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
}

void ShReverbProcessor::put (const juce::String& id, float v)
{
    auto* p = apvts.getParameter (id); p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture();
}

std::vector<std::pair<juce::String, float>> ShReverbProcessor::valuesOf (int i, int which)
{
    const auto& p = presetNamed (i, which);
    std::vector<std::pair<juce::String, float>> v { { ID::of (i, ID::size), p.seconds }, { ID::of (i, ID::color), p.color }, { ID::of (i, ID::duck), p.duck }, { ID::of (i, ID::move), p.move }, { ID::of (i, ID::presence), p.presence }, { ID::of (i, ID::mix), p.mix }, { ID::of (i, ID::delay), p.delay }, { ID::of (i, ID::width), p.width }, { ID::of (i, ID::lowCut), dsp::lowCutOff }, { ID::of (i, ID::highCut), dsp::highCutOff } };
    if (i == 2) v.insert (v.end(), { { ID::sheen, p.sheen }, { ID::duckDry, 1.0f }, { ID::duckReverbs, p.duckReverbs ? 1.0f : 0.0f } });
    return v;
}

void ShReverbProcessor::choosePreset (int i, int which)
{
    if (! juce::isPositiveAndBelow (which, presetCount)) return;
    preset[i] = which; for (const auto& [id, v] : valuesOf (i, which)) put (id, v);
    put (ID::of (i, ID::on), 1); if (i == 2) put (ID::drone, 0);
}

bool ShReverbProcessor::presetIsChanged (int i) const
{
    for (const auto& [id, v] : valuesOf (i, preset[i])) { auto* p = apvts.getParameter (id); if (std::abs (p->getValue() - p->convertTo0to1 (v)) > 0.004f) return true; }
    return false;
}

void ShReverbProcessor::getStateInformation (juce::MemoryBlock& data)
{
    if (auto xml = apvts.copyState().createXml()) { for (int i = 0; i < 3; ++i) xml->setAttribute (ID::of (i, "Preset"), preset[i].load()); xml->setAttribute ("tab", tab.load()); copyXmlToBinary (*xml, data); }
}

void ShReverbProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            for (int i = 0; i < 3; ++i) { const auto name = ID::of (i, "Preset"); preset[i] = juce::jlimit (-1, presetCount - 1, xml->getIntAttribute (name)); xml->removeAttribute (name); } tab = juce::jlimit (0, 2, xml->getIntAttribute ("tab"));
            xml->removeAttribute ("tab"); xml->removeAttribute ("side");       // 1.0 had a sidechain, and noted there whether it was in use
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            if (value (ID::drone) > 0.5f) put (ID::drone, 0);         // the note it held isn't saved, so it would only be holding silence
        }
}

juce::AudioProcessorEditor* ShReverbProcessor::createEditor() { return new ShReverbEditor (*this); }

#ifndef SHREVERB_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShReverbProcessor(); }
#endif
