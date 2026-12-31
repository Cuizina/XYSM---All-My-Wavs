#include "PluginProcessor.h"
#include "PluginEditor.h"

CleanerProcessor::CleanerProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)     // off until a host asks for it, which is what makes Logic show its Side Chain menu
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MakeErCleanerer", createLayout())
{
    using namespace ParamIDs;
    const char* ids[] = { input, mix, output, difference };
    for (int i = 0; i < 4; ++i) values[i] = apvts.getRawParameterValue (ids[i]);
    for (int b = 0; b < bandCount; ++b) for (int i = 0; i < eachCount; ++i) bandValues[b][i] = apvts.getRawParameterValue (idOf (b, each[i]));
}

// Logic keeps automation by position, so new controls go at the end with a higher version, and none is ever taken out.
juce::AudioProcessorValueTreeState::ParameterLayout CleanerProcessor::createLayout()
{
    using Attributes = juce::AudioParameterFloatAttributes; using Text = juce::String;
    const auto digits = [] (const Text& s) { return s.retainCharacters ("-0123456789.").getFloatValue(); };
    auto percent = Attributes().withStringFromValueFunction ([] (float v, int) { return Text (juce::roundToInt (v * 100.0f)) + "%"; })
        .withValueFromStringFunction ([=] (const Text& s) { return juce::jlimit (0.0f, 1.0f, digits (s) / 100.0f); });
    auto plain = [=] (const char* unit, int decimals) { return Attributes().withStringFromValueFunction ([=] (float v, int) { return Text (v, decimals) + unit; }).withValueFromStringFunction (digits); };
    auto pitch = Attributes().withStringFromValueFunction ([] (float v, int) { return v < 1000 ? Text (juce::roundToInt (v)) + " Hz" : Text (v / 1000, 2) + " kHz"; })
        .withValueFromStringFunction ([=] (const Text& s) { return digits (s) * (s.containsIgnoreCase ("k") ? 1000.0f : 1.0f); });

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto number = [&] (const Text& id, const Text& name, juce::NormalisableRange<float> range, float start, const Attributes& text)
    { layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, start, text)); };
    auto button = [&] (const Text& id, const Text& name, bool start)
    { layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, start)); };
    auto choice = [&] (const Text& id, const Text& name, juce::StringArray all, int start)
    { layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, all, start)); };
    // Even steps for the ear: twice as high is the same distance everywhere.
    auto even = [] (float low, float high) { return juce::NormalisableRange<float> (low, high, [] (float a, float b, float p) { return a * std::pow (b / a, p); }, [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); }, [] (float a, float b, float v) { return juce::jlimit (a, b, v); }); };

    number (ParamIDs::input, "Input Gain", { -18, 18, 0.01f }, 0, plain (" dB", 1));
    number (ParamIDs::mix, "Mix", { 0, 1 }, 1, percent);
    number (ParamIDs::output, "Output Gain", { -18, 18, 0.01f }, 0, plain (" dB", 1));
    for (int i = 0; i < bandCount; ++i)
    {
        using namespace ParamIDs;
        const auto& b = presets[startPreset].bands[i]; const Text name = "Band " + Text (i + 1) + " ";
        button (idOf (i, used), name + "In Use", b.used);
        button (idOf (i, on), name + "On", b.on);
        choice (idOf (i, mode), name + "Mode", { "Dynamic", "Spectral" }, b.mode);
        choice (idOf (i, channel), name + "Channel", { "Stereo", "Mid", "Side" }, b.channel);
        choice (idOf (i, kind), name + "Shape", { "Bell", "Low Shelf", "High Shelf" }, b.kind);
        number (idOf (i, freq), name + "Frequency", even (20, 20000), b.freq, pitch);
        number (idOf (i, gain), name + "Gain", { lowest, highest, 0.01f }, b.gain, plain (" dB", 1));
        number (idOf (i, range), name + "Range", { lowest, highest, 0.01f }, b.range, plain (" dB", 1));
        number (idOf (i, threshold), name + "Threshold", { -60, 0, 0.01f }, b.threshold, plain (" dB", 1));
        button (idOf (i, autoThreshold), name + "Auto Threshold", b.autoThreshold);
        number (idOf (i, width), name + "Width", even (0.2f, 4), b.width, plain (" oct", 1));
        number (idOf (i, sharp), name + "Sharpness", { 0, 1 }, b.sharp, percent);
        number (idOf (i, attack), name + "Attack", even (0.5f, 200), b.attack, plain (" ms", 1));
        button (idOf (i, autoAttack), name + "Auto Attack", b.autoAttack);
        number (idOf (i, release), name + "Release", even (10, 2000), b.release, plain (" ms", 0));
        button (idOf (i, autoRelease), name + "Auto Release", b.autoRelease);
    }
    button (ParamIDs::difference, "Hear What It Takes Out", false);
    for (int i = 0; i < bandCount; ++i) layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ParamIDs::idOf (i, ParamIDs::sidechain), 2 }, "Band " + Text (i + 1) + " Sidechain", false));     // new in 1.1
    return layout;
}

// Some processors round a slider's 0 dB to a hair next to it. This makes it exactly 0 again, so an untouched song stays untouched.
static float exact (float db) { return std::round (db * 100) / 100; }

BandSettings CleanerProcessor::band (int which) const
{
    float v[ParamIDs::eachCount]; for (int i = 0; i < ParamIDs::eachCount; ++i) v[i] = bandValues[which][i]->load (std::memory_order_relaxed);
    BandSettings b;
    b.used = v[0] > 0.5f; b.on = v[1] > 0.5f; b.freq = v[2]; b.range = exact (v[3]); b.width = v[4]; b.threshold = v[5]; b.autoThreshold = v[6] > 0.5f;
    b.attack = v[7]; b.autoAttack = v[8] > 0.5f; b.release = v[9]; b.autoRelease = v[10] > 0.5f;
    b.mode = juce::roundToInt (v[11]); b.channel = juce::roundToInt (v[12]); b.kind = juce::roundToInt (v[13]); b.sharp = v[14]; b.gain = exact (v[15]); b.sidechain = v[16] > 0.5f;
    return b;
}

Settings CleanerProcessor::readSettings() const
{
    Settings s; s.input = exact (values[0]->load()); s.mix = values[1]->load(); s.output = exact (values[2]->load()); s.difference = values[3]->load() > 0.5f;
    for (int i = 0; i < bandCount; ++i) s.bands[i] = band (i);
    return s;
}

void CleanerProcessor::put (int which, const char* id, float value)
{
    auto& p = param (which, id); const float to = p.convertTo0to1 (value);
    if (std::abs (to - p.getValue()) < 1.0e-6f) return;
    p.beginChangeGesture(); p.setValueNotifyingHost (to); p.endChangeGesture();
}

static void putAll (CleanerProcessor& p, int i, const BandSettings& b)
{
    using namespace ParamIDs;
    const float v[] = { (float) b.used, (float) b.on, b.freq, b.range, b.width, b.threshold, (float) b.autoThreshold, b.attack, (float) b.autoAttack, b.release, (float) b.autoRelease, (float) b.mode, (float) b.channel, (float) b.kind, b.sharp, b.gain, (float) b.sidechain };
    for (int k = 0; k < eachCount; ++k) p.put (i, each[k], v[k]);
}

void CleanerProcessor::usePreset (int which)
{
    for (int i = 0; i < bandCount; ++i) putAll (*this, i, presets[which].bands[i]);
    preset = which;
}

bool CleanerProcessor::presetChanged() const
{
    if (preset < 0) return false;
    for (int i = 0; i < bandCount; ++i)
    {
        const auto a = band (i); const auto& b = presets[preset].bands[i];
        if (a.used != b.used) return true;
        if (a.used && (a.on != b.on || std::abs (a.freq / b.freq - 1) > 0.005f || std::abs (a.range - b.range) > 0.03f || std::abs (a.gain - b.gain) > 0.03f || std::abs (a.width - b.width) > 0.02f || std::abs (a.sharp - b.sharp) > 0.005f
                       || a.mode != b.mode || a.channel != b.channel || a.kind != b.kind || a.sidechain != b.sidechain || ! a.autoThreshold || ! a.autoAttack || ! a.autoRelease)) return true;
    }
    return false;
}

bool CleanerProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (l.inputBuses.size() > 1) if (const auto& other = l.inputBuses.getReference (1); ! other.isDisabled() && other != juce::AudioChannelSet::stereo() && other != juce::AudioChannelSet::mono()) return false;
    return out == l.getMainInputChannelSet() && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
}

void CleanerProcessor::prepareToPlay (double sampleRate, int)
{
    engine.set (readSettings());
    engine.prepare (sampleRate);
    setLatencySamples (engine.getLatency());
}

void CleanerProcessor::reset() { engine.set (readSettings()); engine.reset(); }

void CleanerProcessor::shareHeard()
{
    const bool was = restore.exchange (false);
    if (was)       // from the song file
    {
        if (heard.has) { heard.to (engine.heard); engine.heardAt = heardAt; engine.everListened = true; engine.listening = false; }
        if (heardSide.has) { heardSide.to (engine.heardSide); engine.everSide = true; engine.sideListening = false; }
        engine.news = true;
    }
    if (const bool on = listens; on != engine.listens) { engine.turnListening (on, ! was); if (on && ! was) wantsListen = false; }
    if (wantsListen.exchange (false)) engine.listen();
}

void CleanerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    shareHeard();
    engine.set (readSettings());
    const int n = buffer.getNumSamples();
    const int main = juce::jmin (getMainBusNumOutputChannels(), buffer.getNumChannels()), more = juce::jmin (getChannelCountOfBus (true, 1), buffer.getNumChannels() - getMainBusNumInputChannels());
    if (main <= 0 || n == 0) return;
    float *l = buffer.getWritePointer (0), *r = main > 1 ? buffer.getWritePointer (1) : nullptr;
    const float* other[2] = {}; for (int c = 0; c < juce::jmin (2, more); ++c) other[c] = buffer.getReadPointer (getMainBusNumInputChannels() + c);
    bool loud = false; for (auto* x : other) loud = loud || (x != nullptr && juce::FloatVectorOperations::findMaximum (x, n) > 1.0e-4f);
    sinceSide = loud ? 0 : sinceSide + n / juce::jmax (8000.0, getSampleRate()); hearsSide = sinceSide < 1;
    engine.solo = isNonRealtime() ? -1 : solo.load();       // a bounce is always the whole song

    const bool was = engine.listening, wasSide = engine.sideListening;
    engine.process (l, r, n, other[0], other[1]);
    if (was && ! engine.listening) { heardAt = engine.heardAt; heard.from (engine.heard); }       // done: keep it for the song file
    if (wasSide && ! engine.sideListening) heardSide.from (engine.heardSide);
    listening = engine.listening; progress = engine.progress();
    for (int i = 0; i < bandCount; ++i)
    {
        const auto& s = engine.shown[(size_t) i]; auto& to = live[(size_t) i];
        to.level = s.level; to.change = s.change; to.bell = s.bell; to.threshold = s.threshold; to.attack = s.attack; to.release = s.release;
    }
    for (int i = 0; i < Spectral::points; ++i) cut[(size_t) i].store (0.5f * (engine.spectral.lanes[0].total[(size_t) i] + engine.spectral.lanes[1].total[(size_t) i]), std::memory_order_relaxed);
    const auto scope = fifo.write (n);
    auto keep = [&] (int start, int size, int from) { for (int i = 0; i < size; ++i) sound[(size_t) (start + i)] = r != nullptr ? 0.5f * (l[from + i] + r[from + i]) : l[from + i]; };
    keep (scope.startIndex1, scope.blockSize1, 0); keep (scope.startIndex2, scope.blockSize2, scope.blockSize1);
    ++beats;
}

void CleanerProcessor::getStateInformation (juce::MemoryBlock& data)
{
    if (auto xml = apvts.copyState().createXml())
    {
        xml->setAttribute ("preset", preset.load()); xml->setAttribute ("zoom", zoom.load()); xml->setAttribute ("listens", listens.load());
        if (heard.has) { xml->setAttribute ("heard", heard.text()); xml->setAttribute ("heardAt", heardAt.load()); }
        if (heardSide.has) xml->setAttribute ("heardSide", heardSide.text());
        copyXmlToBinary (*xml, data);
    }
}

void CleanerProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            preset = juce::jlimit (-1, presetCount - 1, xml->getIntAttribute ("preset", -1)); zoom = juce::jlimit (Graph::usual, Graph::closest, xml->getIntAttribute ("zoom", Graph::usual));
            if (heard.read (xml->getStringAttribute ("heard"))) { heardAt = (float) xml->getDoubleAttribute ("heardAt", -100); restore = true; listening = false; }
            listens = xml->getBoolAttribute ("listens", heard.has);      // songs from 1.0 had it on
            if (heardSide.read (xml->getStringAttribute ("heardSide"))) restore = true;
            for (auto* a : { "preset", "zoom", "heard", "heardAt", "heardSide", "listens" }) xml->removeAttribute (a);
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
        }
}

juce::AudioProcessorEditor* CleanerProcessor::createEditor() { return new CleanerEditor (*this); }

#ifndef CLEANERER_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CleanerProcessor(); }
#endif
