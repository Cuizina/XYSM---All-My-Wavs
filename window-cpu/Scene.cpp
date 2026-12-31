// Opens a plug-in's window on a real desktop, plays it music at normal speed, does its secret code and says how much CPU
// it takes before, during and after the scene. The sound is counted apart from everything else.
#include "PluginEditor.h"
#include <iostream>
#include <thread>
#include <time.h>
#include <sys/resource.h>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static double everyone() { rusage r; getrusage (RUSAGE_SELF, &r); return (double) r.ru_utime.tv_sec + r.ru_utime.tv_usec * 1e-6 + (double) r.ru_stime.tv_sec + r.ru_stime.tv_usec * 1e-6; }
static double mine() { timespec t; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return (double) t.tv_sec + (double) t.tv_nsec * 1e-9; }
static double now() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

static juce::AudioBuffer<float> song()      // two seconds of a beat, over and over
{
    constexpr int n = 96000; juce::AudioBuffer<float> b (2, n); juce::Random r (3); float low = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / 48000.0, k = std::fmod (t, 0.5), h = std::fmod (t, 0.25), s = std::fmod (t + 0.5, 1.0), two = juce::MathConstants<double>::twoPi;
        double v = 0.55 * std::exp (-k * 9) * std::sin (two * (48 * k + 6 * (1 - std::exp (-k * 30))));
        for (double f : { 110.0, 220.5, 277.2, 329.6, 440.0, 880.0 }) v += 0.045 * std::sin (two * f * t);
        for (int c = 0; c < 2; ++c) { const float z = r.nextFloat() * 2 - 1; low += (z - low) * 0.3f; b.setSample (c, i, (float) (v + 0.16 * std::exp (-h * 40) * (z - low) + 0.3 * std::exp (-s * 16) * z)); }
    }
    return b;
}

using Editor = TapeShtEditor;
static void code (juce::AudioProcessor& p)
{
    auto& s = dynamic_cast<TapeShtProcessor&> (p).apvts; const char* const ids[] = { ParamIDs::warm, ParamIDs::color, ParamIDs::rust, ParamIDs::wobble, ParamIDs::aggression, ParamIDs::wobbleMode };
    for (size_t i = 0; i < 6; ++i) { auto* q = s.getParameter (ids[i]); q->setValueNotifyingHost (q->convertTo0to1 (CodeWatcher::code[i])); }
}
static bool playing (Editor& e) { return e.isScenePlaying(); }

struct Window : juce::DocumentWindow
{
    Window (juce::Component* c) : DocumentWindow ("bench", juce::Colours::black, closeButton) { setUsingNativeTitleBar (true); setContentOwned (c, true); setTopLeftPosition (20, 40); setVisible (true); toFront (true); }
    void closeButtonPressed() override {}
};

struct Count : juce::Component { Count() { setInterceptsMouseClicks (false, false); } void paint (juce::Graphics&) override { ++n; } int n = 0; };      // how many pictures are shown

struct App : juce::JUCEApplication, juce::Thread
{
    App() : Thread ("sound") {}
    const juce::String getApplicationName() override { return "bench"; }
    const juce::String getApplicationVersion() override { return "1"; }
    void initialise (const juce::String&) override
    {
        tab = getCommandLineParameters().getIntValue(); Secret::folder() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("scene-bench"); Secret::folder().deleteRecursively(); Secret::folder().createDirectory(); Secret::forgetForTests();
        plugin.reset (createPluginFilter()); block.setSize (2, 512); plugin->setPlayConfigDetails (2, 2, 48000, 512); plugin->prepareToPlay (48000, 512); startThread();
    }
    void shutdown() override { stopThread (4000); window = nullptr; plugin = nullptr; }
    void ui (std::function<void()> f) { juce::WaitableEvent done; juce::MessageManager::callAsync ([&] { f(); done.signal(); }); done.wait(); }

    struct Load { double sound, rest; };
    Load paced (double seconds)
    {
        using Clock = std::chrono::steady_clock; const auto start = Clock::now(); const double all = everyone(), own = mine(), gap = 512 / 48000.0; const int n = juce::roundToInt (seconds / gap);
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c) for (int k = 0; k < 512; ++k) block.setSample (c, k, sound.getSample (c, (at + k) % 96000));
            at = (at + 512) % 96000; plugin->processBlock (block, midi); std::this_thread::sleep_until (start + std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> ((i + 1) * gap)));
        }
        const double took = std::chrono::duration<double> (Clock::now() - start).count(), s = mine() - own; return { 100 * s / took, 100 * (everyone() - all - s) / took };
    }
    void say (const juce::String& what, Load l) { std::cout << "RESULT " << tab << " " << what << " sound " << juce::String (l.sound, 2) << " rest " << juce::String (l.rest, 2) << std::endl; }
    void run() override
    {
        paced (1); say ("closed", paced (3)); double scale = 1;
        ui ([&] { e = dynamic_cast<Editor*> (plugin->createEditorAndMakeActive()); window = std::make_unique<Window> (e); if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) scale = d->scale; });
        paced (7); say ("before", paced (6));
        ui ([&] { code (*plugin); }); bool on = false; for (int i = 0; i < 40 && ! on; ++i) { paced (0.05); ui ([&] { on = playing (*e); }); }
        if (! on) { std::cout << "RESULT " << tab << " the scene never started" << std::endl; juce::MessageManager::callAsync ([] { quit(); }); return; }
        ui ([&] { e->addAndMakeVisible (count); count.setBounds (e->getWidth() / 2, e->getHeight() / 2, 4, 4); count.n = 0;
        });
        const double start = now(); std::vector<Load> parts; while (on && now() - start < 40) { parts.push_back (paced (0.5)); ui ([&] { on = playing (*e); }); }
        const double length = now() - start; int pictures = 0; ui ([&] { pictures = count.n;
            e->removeChildComponent (&count); }); Load mean { 0, 0 }, most { 0, 0 }; juce::String line;
        for (size_t i = 0; i < parts.size(); ++i) { const auto& l = parts[i]; mean.sound += l.sound / (double) parts.size(); mean.rest += l.rest / (double) parts.size(); if (i > 0) { most.sound = std::max (most.sound, 0.5 * (l.sound + parts[i - 1].sound)); most.rest = std::max (most.rest, 0.5 * (l.rest + parts[i - 1].rest)); } line << juce::roundToInt (l.rest) << " "; }
        say ("during", mean); say ("top-second", most); std::cout << "LINE " << tab << " " << juce::String (length, 1) << " s, " << juce::String (pictures / length, 1) << " pictures a second: " << line << std::endl;
        paced (2); say ("after", paced (6)); say ("later", paced (6));
        int ticks = 0; std::unique_ptr<juce::VBlankAttachment> v; ui ([&] { v = std::make_unique<juce::VBlankAttachment> (e, [&] { ++ticks; }); }); paced (2); ui ([&] { v = nullptr; });
        std::cout << "SCREEN " << ticks / 2.0 << " a second, scale " << scale << ", window " << e->getWidth() << " x " << e->getHeight() << std::endl;
        ui ([&] { window = nullptr; }); juce::MessageManager::callAsync ([] { quit(); });
    }
    Count count; int tab = 0, at = 0; juce::AudioBuffer<float> sound = song(), block; juce::MidiBuffer midi; std::unique_ptr<juce::AudioProcessor> plugin; std::unique_ptr<Window> window; Editor* e = nullptr;
};
START_JUCE_APPLICATION (App)
