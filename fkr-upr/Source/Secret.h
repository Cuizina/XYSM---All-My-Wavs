#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <atomic>

// Whether Formant has been found on this computer. Remembered in a small file, so it stays
// found in every song. If the file can't be written it lasts until the host quits.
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
        folder().createDirectory();
        file().create();
    }

    static juce::File& folder()
    {
       #if JUCE_MAC
        static juce::File f (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support/All My Wavs/Fkr Upr"));
       #else
        static juce::File f (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("All My Wavs/Fkr Upr"));
       #endif
        return f;
    }

    static void forgetForTests() { file().deleteFile(); found() = false; looked() = false; }

private:
    static juce::File file() { return folder().getChildFile ("found"); }
    static std::atomic<bool>& found()  { static std::atomic<bool> b { false }; return b; }
    static std::atomic<bool>& looked() { static std::atomic<bool> b { false }; return b; }
};

// Tommy's code: Layers to 0% then 100%, Drive to 0% then 100%, Width to 0% then 100%,
// in that order, all within 10 seconds of Layers reaching 0%. Other moves in between
// don't matter. It goes off once the mouse is let go after Width reaches 100%.
class CodeWatcher
{
public:
    using Values = std::array<float, 3>;          // Layers, Drive, Width (0..1)
    static constexpr double timeLimit = 10.0;

    void reset() { step = 0; }

    // True once, shortly after the code is complete and the mouse is let go.
    bool update (const Values& v, double seconds, bool isDragging)
    {
        if (step > 0 && step < 6 && seconds - started > timeLimit)
            step = 0;

        if (step == 0 && v[0] <= low)
        {
            step = 1;
            started = seconds;
        }
        while (step >= 1 && step < 6)
        {
            const int knob = step / 2;               // 1 -> Layers up, 2 -> Drive down, ...
            const bool wantHigh = (step % 2) == 1;
            if (wantHigh ? v[(size_t) knob] >= high : v[(size_t) knob] <= low)
                ++step;
            else
                break;
        }
        if (step == 6)
        {
            if (seconds - started > timeLimit + 5.0) { step = 0; return false; }   // left waiting with the mouse held
            if (isDragging) { landed = seconds; return false; }
            if (seconds - landed < 0.3 && landed > started) return false;
            step = 0;
            return true;
        }
        landed = seconds;
        return false;
    }

    int progress() const { return step; }

private:
    static constexpr float low = 0.005f, high = 0.995f;
    int step = 0;
    double started = 0, landed = 0;
};
