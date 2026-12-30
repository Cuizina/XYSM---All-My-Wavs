#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <atomic>

// Whether the hidden controls (Low Cut, High Cut and Drone) have been found on this computer. Remembered in a small file,
// so it stays found in every song. If the file can't be written it lasts until the host quits.
struct Secret
{
    static bool isFound()
    {
        if (! found().load() && ! looked().exchange (true))
            found() = file().existsAsFile();
        return found().load();
    }

    static void setFound()
    {
        found() = true;
        file().create();
    }

    static juce::File& folder()
    {
       #if JUCE_MAC
        static juce::File f (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support/All My Wavs/ShReverb"));
       #else
        static juce::File f (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("All My Wavs/ShReverb"));
       #endif
        return f;
    }

    static void forgetForTests() { file().deleteFile(); found() = false; looked() = false; }

private:
    static juce::File file() { return folder().getChildFile ("found"); }
    static std::atomic<bool>& found()  { static std::atomic<bool> b { false }; return b; }
    static std::atomic<bool>& looked() { static std::atomic<bool> b { false }; return b; }
};

// Watches six controls for the code, every Size and every Mix: all of them at the top at once, in any order.
// It also remembers where they were before somebody started trying, to put them back.
class CodeWatcher
{
public:
    static constexpr int size = 6;
    using Values = std::array<float, size>;                         // each reverb's Size and Mix; 0 to 1
    static constexpr Values code { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };

    void start (const Values& now, double seconds)
    {
        home = last = now;
        still.fill (seconds);
        armed = ! matches (now);
        since = seconds;
    }

    // True once, shortly after the last control lands and the mouse is let go.
    bool update (const Values& now, double seconds, bool isDragging)
    {
        for (size_t i = 0; i < size; ++i)
        {
            if (std::abs (now[i] - last[i]) > 0.002f)
            {
                last[i] = now[i];
                still[i] = seconds;
            }
            // A control that has rested somewhere belongs there. Sitting at its place in the
            // code counts only after a good while: somebody may still be working it out.
            const bool onCode = std::abs (now[i] - code[i]) < tolerance;
            if (seconds - still[i] > (onCode ? 90.0 : 5.0))
                home[i] = now[i];
        }

        if (! matches (now)) { armed = true; since = seconds; return false; }
        if (isDragging) { since = seconds; return false; }
        if (! armed || seconds - since < 0.3) return false;
        armed = false;
        return true;
    }

    const Values& whereTheyWere() const { return home; }

private:
    static constexpr float tolerance = 0.005f;
    static bool matches (const Values& v)
    {
        for (size_t i = 0; i < size; ++i)
            if (std::abs (v[i] - code[i]) >= tolerance) return false;
        return true;
    }

    Values home {}, last {};
    std::array<double, size> still {};
    double since = 0;
    bool armed = false;
};
