#include "Checker.h"
#if JUCE_MAC
 #include <AudioToolbox/AudioToolbox.h>
#endif

std::vector<Installed> findInstalled()
{
    std::vector<Installed> all;
   #if JUCE_MAC
    for (const auto& id : juce::AudioUnitPluginFormat().searchPathsForPlugins ({}, true, false))
    {
        // An id ends in the type, the plug-in's code and its maker's code: "AudioUnit:Effects/aufx,Shrv,Amwv".
        const auto codes = juce::StringArray::fromTokens (id.fromLastOccurrenceOf ("/", false, false), ",", {});
        if (codes.size() != 3) continue;
        const auto code = [&] (int i) { const auto s = codes[i].paddedRight (' ', 4); return (OSType) (((juce::uint32) s[0] << 24) | ((juce::uint32) s[1] << 16) | ((juce::uint32) s[2] << 8) | (juce::uint32) s[3]); };
        AudioComponentDescription d {}; d.componentType = code (0); d.componentSubType = code (1); d.componentManufacturer = code (2);
        if (d.componentType != kAudioUnitType_Effect && d.componentType != kAudioUnitType_MusicEffect) continue;
        const auto part = AudioComponentFindNext (nullptr, &d); if (part == nullptr) continue;
        CFStringRef text = nullptr; AudioComponentCopyName (part, &text); if (text == nullptr) continue;
        const auto full = juce::String::fromCFString (text); CFRelease (text);
        UInt32 v = 0; AudioComponentGetVersion (part, &v);
        const bool named = full.contains (":");
        all.push_back ({ "AudioUnit", id, (named ? full.fromFirstOccurrenceOf (":", false, false) : full).trim(), named ? full.upToFirstOccurrenceOf (":", false, false).trim() : juce::String(),
                         juce::String ((int) (v >> 16)) + "." + juce::String ((int) ((v >> 8) & 255)) + "." + juce::String ((int) (v & 255)) });
    }
   #endif
    juce::VST3PluginFormat vst3;
    for (const auto& path : vst3.searchPathsForPlugins (vst3.getDefaultLocationsToSearch(), true, false))
    {
        const juce::File file (path);
        // Many makers keep theirs in a folder of their own. What's inside a VST3 only shows once it's loaded.
        const auto folder = file.getParentDirectory().getFileName(); 
        all.push_back ({ "VST3", path, file.getFileNameWithoutExtension(), folder.equalsIgnoreCase ("VST3") || folder.equalsIgnoreCase (".vst3") ? juce::String() : folder, {} });
    }
    const auto ours = [] (const Installed& p) { return p.maker == "All My Wavs" ? 0 : p.maker.isEmpty() ? 2 : 1; };
    std::sort (all.begin(), all.end(), [&] (const Installed& a, const Installed& b)
    {
        if (ours (a) != ours (b)) return ours (a) < ours (b);
        if (const int c = a.maker.compareIgnoreCase (b.maker)) return c < 0;
        return a.name.compareIgnoreCase (b.name) < 0;
    });
    return all;
}
