#pragma once
#include <juce_core/juce_core.h>
#include <vector>

// Whether the hidden boxes have been found on this computer. Remembered in a small file, so they
// stay found in every song. If the file can't be written it lasts until the host quits.
struct Secret
{
    static bool isFound() { if (! found().load() && ! looked().exchange (true)) found() = file().existsAsFile(); return found().load(); }
    static void setFound() { found() = true; file().create(); }
    static void forgetForTests() { file().deleteFile(); found() = false; looked() = false; }

    static juce::File& folder()
    {
       #if JUCE_MAC
        static juce::File f (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support/All My Wavs/Sucky Sucky"));
       #else
        static juce::File f (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("All My Wavs/Sucky Sucky"));
       #endif
        return f;
    }

private:
    static juce::File file() { return folder().getChildFile ("found"); }
    static std::atomic<bool>& found()  { static std::atomic<bool> b { false }; return b; }
    static std::atomic<bool>& looked() { static std::atomic<bool> b { false }; return b; }
};

// The code: the dial from 0 to 100% three times, ending at the top, within ten seconds.
// It is only told about moves by hand, so a song that moves the dial can't set it off.
class CodeWatcher
{
public:
    bool moved (float value, double seconds)       // true at the moment the code is complete
    {
        const bool top = value > 0.995f, bottom = value < 0.005f;
        if (top || bottom)
        {
            if (ends.empty() || ends.back().top != top) ends.push_back ({ top, seconds });
            else if (ends.size() == 1) ends.back().when = seconds;      // still waiting to leave
            if (ends.size() > 6) ends.erase (ends.begin());
        }
        if (! top || ends.size() < 6 || ends.front().top || seconds - ends.front().when > 10) return false;
        ends.clear(); return true;
    }

private:
    struct End { bool top; double when; };
    std::vector<End> ends;
};
