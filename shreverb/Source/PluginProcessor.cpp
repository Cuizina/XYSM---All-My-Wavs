#include "PluginProcessor.h"
#include "PluginEditor.h"

ShReverbProcessor::ShReverbProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)     // off until a host asks for it, which is what makes Logic show its Side Chain menu
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ShReverb", layout())
{
    const auto raw = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    for (int i = 0; i < 3; ++i)
        room[i] = { raw (ID::of (i, ID::on)), raw (ID::of (i, ID::size)), raw (ID::of (i, ID::color)), raw (ID::of (i, ID::duck)), raw (ID::of (i, ID::move)), raw (ID::of (i, ID::presence)), raw (ID::of (i, ID::mix)) };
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
    const auto tint = Text().withStringFromValueFunction ([] (float v, int) { const int p = juce::roundToInt (v * 200 - 100); return p == 0 ? juce::String ("Neutral") : (p < 0 ? "Warm " : "Cold ") + juce::String (std::abs (p)) + "%"; })
                            .withValueFromStringFunction ([number] (const juce::String& s) { const float v = number (s) / 200; return juce::jlimit (0.0f, 1.0f, s.containsIgnoreCase ("warm") || s.trimStart().startsWithChar ('-') ? 0.5f - v : 0.5f + v); });

    juce::AudioProcessorValueTreeState::ParameterLayout all;
    const auto id = [] (const juce::String& s) { return juce::ParameterID { s, 1 }; };
    for (int i = 0; i < 3; ++i)
    {
        const auto& r = presets[i][0]; const juce::String name (ID::roomNames[i]); const auto lo = (float) shortest (i), hi = (float) longest (i);
        const juce::NormalisableRange<float> seconds (lo, hi, [] (float a, float b, float t) { return a * std::pow (b / a, t); }, [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); });
        all.add (std::make_unique<Bool>  (id (ID::of (i, ID::on)), name + " On", i == 0));
        all.add (std::make_unique<Float> (id (ID::of (i, ID::size)), name + " Size", seconds, r.seconds, time));
        const auto add = [&] (const char* what, const juce::String& called, float start, const Text& text) { all.add (std::make_unique<Float> (id (ID::of (i, what)), name + " " + called, juce::NormalisableRange<float> (0, 1), start, text)); };
        add (ID::color, "Color", r.color, tint); add (ID::duck, "Duck", r.duck, percent); add (ID::move, "Move", r.move, percent); add (ID::presence, "Presence", r.presence, percent); add (ID::mix, "Mix", r.mix, percent);
    }
    all.add (std::make_unique<Float> (id (ID::sheen), "Sheen Amount", juce::NormalisableRange<float> (0, 1), presets[2][0].sheen, percent));
    all.add (std::make_unique<Bool> (id (ID::drone), "Sheen Drone", false));
    all.add (std::make_unique<Bool> (id (ID::duckDry), "Sheen Ducks Under Dry", true));
    all.add (std::make_unique<Bool> (id (ID::duckReverbs), "Sheen Ducks Under Reverbs", presets[2][0].duckReverbs));
    all.add (std::make_unique<Bool> (id (ID::dry), "Dry On", true));
    return all;
}

dsp::Settings ShReverbProcessor::read() const
{
    dsp::Settings s;
    for (int i = 0; i < 3; ++i) { const auto& r = room[i]; s.room[i] = { *r.on > 0.5f, (double) *r.size, *r.color, *r.duck, *r.move, *r.presence, *r.mix }; }
    s.sheen = *sheen; s.drone = *drone > 0.5f; s.duckDry = *duckDry > 0.5f; s.duckReverbs = *duckReverbs > 0.5f; s.dry = *dry > 0.5f;
    return s;
}

bool ShReverbProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet(), mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (l.inputBuses.size() > 1) if (const auto& side = l.inputBuses.getReference (1); ! side.isDisabled() && side != stereo && side != mono) return false;
    return (out == stereo && (in == stereo || in == mono)) || (out == mono && in == mono);
}

void ShReverbProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    spare.assign ((size_t) juce::jmax (1, samplesPerBlock), 0.0f);
    rate = sampleRate; sideSilent = 0; side.setSize (2, juce::jmax (1, samplesPerBlock)); engine.set (read()); engine.prepare (sampleRate);
}

// There's no button for the sidechain: picking a track in the host's menu is enough. But a plug-in can't ask whether one is
// picked. With none, Logic sends the track's own sound (so Duck follows the dry, as it should) and other hosts may send silence.
// So: anything at all coming in counts as a track, and it goes on counting through its gaps, where nothing should duck.
// Only when it has been completely silent for half a minute of playing does Duck go back to the dry sound.
bool ShReverbProcessor::follow (int samples, float sideLevel, float level)
{
    if (sideLevel > 1e-7f) { sideSilent = 0; useSide = true; }
    else if (useSide && level > 1e-4f && (sideSilent += samples) > 30 * rate) useSide = false;
    return useSide;
}

void ShReverbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), ins = getMainBusNumInputChannels(), outs = getMainBusNumOutputChannels(), more = juce::jmin (getChannelCountOfBus (true, 1), buffer.getNumChannels() - ins);
    if (n == 0 || buffer.getNumChannels() == 0) return;
    engine.set (read());
    // The sidechain's channels come after the input's. With one input and two outputs they'd be written over, so it's copied out first.
    const float *sideL = nullptr, *sideR = nullptr;
    float heard = 0; for (int c = 0; c < more; ++c) heard = juce::jmax (heard, buffer.getMagnitude (ins + c, 0, n));
    if (follow (n, heard, buffer.getMagnitude (0, 0, n)) && more > 0 && n <= side.getNumSamples()) { for (int c = 0; c < 2; ++c) side.copyFrom (c, 0, buffer, ins + juce::jmin (c, more - 1), 0, n); sideL = side.getReadPointer (0); sideR = side.getReadPointer (1); }
    float* l = buffer.getWritePointer (0);
    if (outs > 1 && buffer.getNumChannels() > 1)
    {
        float* r = buffer.getWritePointer (1);
        if (ins < 2) juce::FloatVectorOperations::copy (r, l, n);
        engine.process (l, r, n, sideL, sideR);
    }
    else
        for (int at = 0; at < n; at += (int) spare.size())          // one channel: both sides of the reverbs, folded together
        {
            const int m = juce::jmin ((int) spare.size(), n - at);
            juce::FloatVectorOperations::copy (spare.data(), l + at, m); engine.process (l + at, spare.data(), m, sideL != nullptr ? sideL + at : nullptr, sideR != nullptr ? sideR + at : nullptr);
            for (int i = 0; i < m; ++i) l[at + i] = 0.5f * (l[at + i] + spare[(size_t) i]);
        }
    for (int c = outs; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    loudness = buffer.getMagnitude (0, 0, n);
}

void ShReverbProcessor::put (const juce::String& id, float v)
{
    auto* p = apvts.getParameter (id); p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture();
}

std::vector<std::pair<juce::String, float>> ShReverbProcessor::valuesOf (int i, int which)
{
    const auto& p = presets[i][(size_t) which];
    std::vector<std::pair<juce::String, float>> v { { ID::of (i, ID::size), p.seconds }, { ID::of (i, ID::color), p.color }, { ID::of (i, ID::duck), p.duck }, { ID::of (i, ID::move), p.move }, { ID::of (i, ID::presence), p.presence }, { ID::of (i, ID::mix), p.mix } };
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
    if (auto xml = apvts.copyState().createXml()) { for (int i = 0; i < 3; ++i) xml->setAttribute (ID::of (i, "Preset"), preset[i].load()); xml->setAttribute ("tab", tab.load()); xml->setAttribute ("side", useSide.load()); copyXmlToBinary (*xml, data); }
}

void ShReverbProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            for (int i = 0; i < 3; ++i) { const auto name = ID::of (i, "Preset"); preset[i] = juce::jlimit (0, presetCount - 1, xml->getIntAttribute (name)); xml->removeAttribute (name); } tab = juce::jlimit (0, 2, xml->getIntAttribute ("tab"));
            useSide = xml->getBoolAttribute ("side"); xml->removeAttribute ("tab"); xml->removeAttribute ("side");
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            if (value (ID::drone) > 0.5f) put (ID::drone, 0);         // the note it held isn't saved, so it would only be holding silence
        }
}

juce::AudioProcessorEditor* ShReverbProcessor::createEditor() { return new ShReverbEditor (*this); }

#ifndef SHREVERB_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShReverbProcessor(); }
#endif
