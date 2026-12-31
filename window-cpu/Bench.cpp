// Opens a plug-in's window on a real desktop, plays it music at normal speed and says how much CPU everything but the sound takes.
//   bench live [size] [page]    in a real window. page: keep the whole page as one picture
//   bench draw folder           draws the same moments into pictures, at 1x and 2x, and times that
#include "PluginEditor.h"
#include <iostream>
#include <thread>
#include <time.h>
#if ! JUCE_WINDOWS
 #include <sys/resource.h>
#endif
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static double everyone() { rusage r; getrusage (RUSAGE_SELF, &r); return (double) r.ru_utime.tv_sec + r.ru_utime.tv_usec * 1e-6 + (double) r.ru_stime.tv_sec + r.ru_stime.tv_usec * 1e-6; }
static double mine() { timespec t; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return (double) t.tv_sec + (double) t.tv_nsec * 1e-9; }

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

struct Player
{
    Player() : sound (song()), plugin (createPluginFilter()) { block.setSize (2, 512); plugin->setRateAndBufferSizeDetails (48000, 512); plugin->prepareToPlay (48000, 512); }
    void play() { for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) block.setSample (c, i, sound.getSample (c, (at + i) % 96000)); at = (at + 512) % 96000; plugin->processBlock (block, midi); }
    juce::AudioBuffer<float> sound, block; juce::MidiBuffer midi; std::unique_ptr<juce::AudioProcessor> plugin; int at = 0;
};

struct Window : juce::DocumentWindow
{
    Window (juce::Component* c) : DocumentWindow ("bench", juce::Colours::black, closeButton) { setUsingNativeTitleBar (true); setContentOwned (c, true); setTopLeftPosition (20, 40); setVisible (true); toFront (true); }
    void closeButtonPressed() override {}
};

struct Count : juce::Component { Count() { setInterceptsMouseClicks (false, false); } void paint (juce::Graphics&) override { ++n; } std::atomic<int> n { 0 }; };      // how many pictures a second

struct App : juce::JUCEApplication, juce::Thread
{
    App() : Thread ("sound") {}
    const juce::String getApplicationName() override { return "bench"; }
    const juce::String getApplicationVersion() override { return "1"; }
    void initialise (const juce::String&) override
    {
        words = getCommandLineParameterArray(); player = std::make_unique<Player>();
        if (words[0] == "draw") { draw (juce::File (words[1])); quit(); } else startThread();
    }
    void shutdown() override { stopThread (4000); window = nullptr; player = nullptr; }
    void ui (std::function<void()> f) { juce::WaitableEvent done; juce::MessageManager::callAsync ([&] { f(); done.signal(); }); done.wait(); }
    double paced (double seconds)
    {
        using Clock = std::chrono::steady_clock; const auto start = Clock::now(); const double all = everyone(), own = mine(), gap = 512 / 48000.0; const int n = (int) (seconds / gap);
        for (int i = 0; i < n; ++i) { player->play(); std::this_thread::sleep_until (start + std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> ((i + 1) * gap))); }
        return 100 * (everyone() - all - (mine() - own)) / std::chrono::duration<double> (Clock::now() - start).count();
    }
    void run() override
    {
        paced (1); const double closed = paced (3); float size = words.size() > 1 ? words[1].getFloatValue() : 1; double scale = 1;
        ui ([&]
        {
            auto* e = player->plugin->createEditorAndMakeActive(); if (size != 1) e->setSize (juce::roundToInt ((float) e->getWidth() * size), juce::roundToInt ((float) e->getHeight() * size));
            if (words.contains ("page")) { auto* page = e->getChildComponent (0); page->setOpaque (true); page->setBufferedToImage (true); }
            if (words.contains ("nopage")) e->setBufferedToImage (false);
            e->addAndMakeVisible (count); count.setBounds (e->getWidth() / 4, e->getHeight() / 2, 4, 4);
           #if CLEANER
            if (words.contains ("band")) dynamic_cast<CleanerEditor*> (e)->graph.select (2);      // with a band's panel open
           #endif
            window = std::make_unique<Window> (e); if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) scale = d->scale;
        });
        paced (2); std::cout << "OPEN" << std::endl; const int before = count.n; double mainly = 0; ui ([&] { mainly = -mine(); }); const double open = paced (8); ui ([&] { mainly += mine(); }); const int pictures = count.n - before;
        std::cout << "RESULT " << words.joinIntoString (" ") << ": window +" << juce::String (open - closed, 1) << "% of a core (closed " << juce::String (closed, 1) << "%, " << juce::String (pictures / 8.0, 1) << " pictures a second, " << juce::String (mainly * 1000 / juce::jmax (1, pictures), 1) << " ms of the window's own thread for each, screen scale " << scale << ")" << std::endl;
        ui ([&] { if (auto* p = count.getParentComponent()) p->removeChildComponent (&count); window = nullptr; }); juce::MessageManager::callAsync ([] { quit(); });
    }
    void draw (const juce::File& folder)
    {
        folder.createDirectory(); auto& e = *dynamic_cast<EDITOR*> (player->plugin->createEditorAndMakeActive()); double due = 0; int frame = 0;
        auto step = [&] { for (due += 48000 / 60.0; due >= 512; due -= 512) player->play(); e.step (1 / 60.0); ++frame; };
        for (int i = 0; i < 150; ++i) step();
        for (int scale : { 1, 2 })
        {
            juce::Image im (juce::Image::RGB, e.getWidth() * scale, e.getHeight() * scale, true); double sum = 0; juce::MessageManager::getInstance();
            for (int i = 0; i < 40; ++i)
            {
                step(); { juce::Graphics g (im); g.addTransform (juce::AffineTransform::scale ((float) scale)); const double t = mine(); e.paintEntireComponent (g, true); if (i >= 10) sum += mine() - t; }
                if (i % 13 == 0) { juce::FileOutputStream out (folder.getChildFile (juce::String (scale) + "x-" + juce::String (i) + ".png")); out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (im, out); }
            }
            std::cout << "DRAW " << scale << "x: " << juce::String (sum / 30 * 1000, 2) << " ms a picture" << std::endl;
        }
        delete &e;
    }
    juce::StringArray words; std::unique_ptr<Player> player; std::unique_ptr<Window> window; Count count;
};
START_JUCE_APPLICATION (App)
