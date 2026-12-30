#include "Checker.h"
#include "Speed.h"
#include <ctime>
#include <random>
#include <unistd.h>

//==============================================================================
juce::var Result::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("sound", sound); o->setProperty ("worst", worst); o->setProperty ("silent", silent); o->setProperty ("drawing", drawing); o->setProperty ("live", live); o->setProperty ("speed", speed);
    o->setProperty ("delay", delay); o->setProperty ("name", name); o->setProperty ("maker", maker); o->setProperty ("version", version); o->setProperty ("error", error);
    return o;
}
Result Result::fromVar (const juce::var& v)
{
    Result r; r.sound = v["sound"]; r.worst = v["worst"]; r.silent = v["silent"]; r.drawing = v["drawing"]; r.live = v["live"]; r.speed = v["speed"]; r.delay = v["delay"];
    r.name = v["name"].toString(); r.maker = v["maker"].toString(); r.version = v["version"].toString(); r.error = v["error"].toString(); return r;
}
juce::var Job::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", plugin.format); o->setProperty ("id", plugin.id); o->setProperty ("name", plugin.name); o->setProperty ("maker", plugin.maker); o->setProperty ("version", plugin.version);
    o->setProperty ("rate", setup.rate); o->setProperty ("block", setup.block); o->setProperty ("window", setup.window); o->setProperty ("state", state);
    return o;
}
Job Job::fromVar (const juce::var& v)
{
    return { { v["format"].toString(), v["id"].toString(), v["name"].toString(), v["maker"].toString(), v["version"].toString() }, { v["rate"], v["block"], v["window"] }, v["state"].toString(), v["knobs"] };
}

//==============================================================================
namespace
{
double seconds (clockid_t c) { timespec t; clock_gettime (c, &t); return (double) t.tv_sec + 1e-9 * (double) t.tv_nsec; }
double mine()   { return seconds (CLOCK_THREAD_CPUTIME_ID); }

// What a Mac with an M1 gets for each part of Speed.h, and its place on the scale of Computers.h.
constexpr std::array<double, 4> typical { 1, 1, 1, 1 }; constexpr double typicalSpeed = 2190;
double speedOfThisComputer() { const auto p = Speed::parts(); double sum = 0; for (size_t i = 0; i < p.size(); ++i) sum += std::log (p[i] / typical[i]); return typicalSpeed * std::exp (sum / (double) p.size()); }

double everyone() { return seconds (CLOCK_PROCESS_CPUTIME_ID); }

// Kick, snare-like noise and chords, different left and right. It loops, and is made before any clock starts.
juce::AudioBuffer<float> compose (double rate)
{
    constexpr double length = 10; const int n = (int) (length * rate); juce::AudioBuffer<float> song (2, n); std::mt19937 dice (1);
    const double notes[4][3] = { { 220, 261.6, 329.6 }, { 174.6, 220, 261.6 }, { 130.8, 164.8, 196 }, { 196, 246.9, 293.7 } }, turn = juce::MathConstants<double>::twoPi;
    for (int c = 0; c < 2; ++c)
    {
        double dull = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / rate, beat = std::fmod (t, 0.5), back = std::fmod (t + 0.5, 1.0), fade = std::exp (-std::fmod (t, 2.5) * 1.2);
            double v = 0.4 * std::exp (-beat * 14) * std::sin (turn * (50 * beat + 4 * (1 - std::exp (-beat * 30))));
            dull += 0.35 * ((double) dice() / 2147483648.0 - 1 - dull); v += 0.5 * dull * std::exp (-back * 18);
            for (int k = 0; k < 3; ++k) for (int h = 1; h < 6; ++h) v += 0.05 * fade / h * std::sin (turn * notes[(int) (t / 2.5) % 4][k] * h * t + c * k);
            song.setSample (c, i, (float) v);
        }
    }
    return song;
}

// A song playing at 120, for plug-ins that follow the tempo.
struct Transport : juce::AudioPlayHead
{
    double rate = 48000; std::atomic<juce::int64> at { 0 };
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; const auto now = at.load(); const double s = (double) now / rate;
        p.setTimeInSamples (now); p.setTimeInSeconds (s); p.setBpm (120.0); p.setTimeSignature (TimeSignature { 4, 4 }); p.setPpqPosition (s * 2); p.setPpqPositionOfLastBarStart (4 * std::floor (s / 2)); p.setIsPlaying (true);
        return p;
    }
};

std::unique_ptr<juce::AudioPluginInstance> load (const Job& job, juce::String& error)
{
    juce::AudioPluginFormatManager formats; juce::addDefaultFormatsToManager (formats);
    for (auto* f : formats.getFormats())
        if (f->getName() == job.plugin.format)
        {
            juce::OwnedArray<juce::PluginDescription> found; f->findAllTypesForFile (found, job.plugin.id);
            for (auto* d : found)
                if (! d->isInstrument || d == found.getLast())
                    if (auto p = formats.createPluginInstance (*d, job.setup.rate, job.setup.block, error))
                    {
                        p->enableAllBuses(); p->disableNonMainBuses();
                        juce::AudioProcessor::BusesLayout stereo = p->getBusesLayout();
                        for (auto* buses : { &stereo.inputBuses, &stereo.outputBuses }) if (! buses->isEmpty()) buses->getReference (0) = juce::AudioChannelSet::stereo();
                        p->setBusesLayout (stereo);
                        if (job.state.isNotEmpty()) { juce::MemoryBlock b; if (b.fromBase64Encoding (job.state)) p->setStateInformation (b.getData(), (int) b.getSize()); }
                        if (auto* knobs = job.knobs.getDynamicObject())
                            for (auto& k : knobs->getProperties())
                            {
                                bool there = false; for (auto* q : p->getParameters()) if (q->getName (100) == k.name.toString()) { q->setValueNotifyingHost ((float) (double) k.value); there = true; }
                                if (! there) { error = "No knob called " + k.name.toString(); return {}; }
                            }
                        return p;
                    }
        }
    if (error.isEmpty()) error = "It couldn't be loaded";
    return {};
}

struct Shown : juce::DocumentWindow
{
    Shown (juce::AudioProcessor& p, const juce::String& title, std::function<void()> closed, bool onTop = false) : DocumentWindow (title, juce::Colour (0xff031524), DocumentWindow::closeButton), onClose (std::move (closed))
    {
        setUsingNativeTitleBar (true); setAlwaysOnTop (onTop);        // before the editor goes in, since it can remake the window
        auto* editor = p.createEditorAndMakeActive(); if (editor == nullptr) editor = new juce::GenericAudioProcessorEditor (p);
        setContentOwned (editor, true); setResizable (editor->isResizable(), false); centreWithSize (getWidth(), getHeight()); setVisible (true); toFront (true);
    }
    ~Shown() override { clearContentComponent(); }
    void closeButtonPressed() override { onClose(); }
    std::function<void()> onClose;
};

//==============================================================================
struct Meter : juce::Thread
{
    Meter (const Job& j, std::function<void (Result)> f) : Thread ("Meter"), job (j), done (std::move (f)) { startThread (Priority::highest); }
    ~Meter() override { signalThreadShouldExit(); notify(); stopThread (4000); shown = nullptr; plugin = nullptr; }

    template <typename Work> bool onMessageThread (Work work)
    {
        juce::WaitableEvent ready; auto call = [&] { work(); ready.signal(); };
        juce::MessageManager::callAsync (call); while (! ready.wait (50)) if (threadShouldExit()) return false; return true;
    }

    // Plays one buffer. Only the plug-in's own call is on the clock, not getting its sound ready.
    double play (bool silence)
    {
        const int n = job.setup.block; const auto at = (int) (transport.at.load() % song.getNumSamples());
        for (int c = 0; c < sound.getNumChannels(); ++c)
            if (silence || c >= 2) sound.clear (c, 0, n);
            else { const int first = juce::jmin (n, song.getNumSamples() - at); sound.copyFrom (c, 0, song, c, at, first); if (first < n) sound.copyFrom (c, first, song, c, 0, n - first); }
        midi.clear(); const double start = mine(); plugin->processBlock (sound, midi); const double used = mine() - start;
        transport.at += n; return used;
    }
    int blocks (double length) const { return juce::jmax (1, (int) std::ceil (length * job.setup.rate / job.setup.block)); }
    double fast (double length, bool silence, std::vector<double>* each = nullptr)      // as fast as it goes; returns the share of a core
    {
        const int n = blocks (length); double sum = 0;
        for (int i = 0; i < n && ! threadShouldExit(); ++i) { const double t = play (silence); sum += t; if (each != nullptr) { if (i < (int) each->size()) (*each)[(size_t) i] = juce::jmin ((*each)[(size_t) i], t); else each->push_back (t); } }
        return 100 * sum / (n * job.setup.block / job.setup.rate);
    }
    struct Paced { double call, others; };
    Paced paced (double length)       // at the speed a DAW plays
    {
        using Clock = std::chrono::steady_clock; const double gap = job.setup.block / job.setup.rate; const int n = blocks (length); double sum = 0;
        const auto start = Clock::now(); const double all = everyone(), own = mine();
        for (int i = 0; i < n && ! threadShouldExit(); ++i) { sum += play (false); std::this_thread::sleep_until (start + std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> ((i + 1) * gap))); }
        const double took = std::chrono::duration<double> (Clock::now() - start).count();
        return { 100 * sum / (n * gap), 100 * (everyone() - all - (mine() - own)) / took };
    }

    void run() override
    {
        juce::ScopedNoDenormals quick; song = compose (job.setup.rate); result.speed = speedOfThisComputer(); transport.rate = job.setup.rate;
        if (! onMessageThread ([this]
        {
            plugin = load (job, result.error); if (plugin == nullptr) return;
            plugin->setPlayHead (&transport); plugin->setRateAndBufferSizeDetails (job.setup.rate, job.setup.block); plugin->prepareToPlay (job.setup.rate, job.setup.block);
            const auto d = plugin->getPluginDescription(); result.name = d.name; result.maker = d.manufacturerName; result.version = d.version; result.delay = plugin->getLatencySamples();
        })) return;
        if (plugin == nullptr) return finish();
        sound.setSize (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), job.setup.block);
        wait (300);         // some finish loading on their own time

        // Five passes over the same ten seconds. The middle average counts. A moment is only as bad as its best pass,
        // because the plug-in's own busy moments come back every time and the computer's don't.
        // A pass is a whole number of 16384 samples, so work a plug-in only does every so often lands on the same buffers each time.
        std::vector<double> passes, each; const double pass = std::ceil (10 * job.setup.rate / 16384) * 16384 / job.setup.rate - 1e-6;
        fast (2, false); const double all = everyone(), own = mine();
        for (int i = 0; i < 5; ++i) { transport.at = 0; passes.push_back (fast (pass, false, &each)); }
        std::sort (passes.begin(), passes.end()); result.sound = passes[2];
        // Threads a plug-in works with on the side work harder when the music goes by faster. Timers don't, so they hardly show here.
        const double helpers = 100 * (everyone() - all - (mine() - own)) / (5 * pass); if (helpers > 0.02 * result.sound) result.sound += helpers;
        result.worst = 100 * *std::max_element (each.begin(), each.end()) / (job.setup.block / job.setup.rate);

        const auto closed = paced (2.5); result.live = closed.call;
        if (job.setup.window)
        {
            if (! onMessageThread ([this] { shown = std::make_unique<Shown> (*plugin, "Testing " + plugin->getName(), [] {}, true); })) return;
            paced (1.2);        // the first picture is always extra work
            result.drawing = juce::jmax (0.0, paced (3).others - closed.others);
            if (! onMessageThread ([this] { shown = nullptr; })) return;
        }
        fast (15, true); result.silent = fast (3, true);        // long enough for most echoes and reverbs to die away
        finish();
    }
    void finish() { if (! threadShouldExit()) juce::MessageManager::callAsync ([f = done, r = result] { f (r); }); }

    const Job job; std::function<void (Result)> done; Result result; Transport transport;
    juce::AudioBuffer<float> song, sound; juce::MidiBuffer midi; std::unique_ptr<juce::AudioPluginInstance> plugin; std::unique_ptr<Shown> shown;
};

struct Adjuster : Shown
{
    Adjuster (std::unique_ptr<juce::AudioPluginInstance> p, std::function<void (juce::String, juce::String)> f)
        : Shown (*p, p->getName() + " - set it up, then close this window", [this] { juce::MemoryBlock b; plugin->getStateInformation (b); done (b.toBase64Encoding(), {}); }), plugin (std::move (p)), done (std::move (f)) {}
    ~Adjuster() override { clearContentComponent(); }
    std::unique_ptr<juce::AudioPluginInstance> plugin; std::function<void (juce::String, juce::String)> done;
};
}

std::unique_ptr<juce::Thread> measure (const Job& job, std::function<void (Result)> done) { return std::make_unique<Meter> (job, std::move (done)); }

juce::String knobsOf (const Job& job)
{
    juce::String error, t; if (auto p = load (job, error)) for (auto* q : p->getParameters()) t << q->getName (100) << " = " << q->getValue() << " (" << q->getCurrentValueAsText() << ")\n"; return t + error;
}

std::unique_ptr<juce::DocumentWindow> adjust (const Job& job, std::function<void (juce::String, juce::String)> done)
{
    juce::String error; auto p = load (job, error); if (p == nullptr) { done ({}, error); return {}; }
    p->prepareToPlay (job.setup.rate, job.setup.block); return std::make_unique<Adjuster> (std::move (p), std::move (done));
}
