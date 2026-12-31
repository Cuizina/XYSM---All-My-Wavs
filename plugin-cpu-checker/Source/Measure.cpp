#include "Checker.h"
#include <ctime>
#include <map>
#include <numeric>
#include <random>
#include <unistd.h>

//==============================================================================
juce::var Result::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("sound", sound); o->setProperty ("worst", worst); o->setProperty ("silent", silent); o->setProperty ("drawing", drawing); o->setProperty ("live", live);
    o->setProperty ("delay", delay); o->setProperty ("name", name); o->setProperty ("maker", maker); o->setProperty ("version", version); o->setProperty ("error", error); o->setProperty ("how", how); o->setProperty ("mix", mix); o->setProperty ("tried", tried);
    return o;
}
Result Result::fromVar (const juce::var& v)
{
    Result r; r.sound = v["sound"]; r.worst = v["worst"]; r.silent = v["silent"]; r.drawing = v["drawing"]; r.live = v["live"]; r.delay = v["delay"];
    r.name = v["name"].toString(); r.maker = v["maker"].toString(); r.version = v["version"].toString(); r.error = v["error"].toString(); r.how = v["how"].toString(); r.mix = v["mix"].toString(); r.tried = v["tried"]; return r;
}
juce::var Job::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", plugin.format); o->setProperty ("id", plugin.id); o->setProperty ("name", plugin.name); o->setProperty ("maker", plugin.maker); o->setProperty ("version", plugin.version);
    o->setProperty ("rate", setup.rate); o->setProperty ("block", setup.block); o->setProperty ("window", setup.window); o->setProperty ("state", state); o->setProperty ("find", find); o->setProperty ("known", known); o->setProperty ("knownFor", knownFor);
    return o;
}
Job Job::fromVar (const juce::var& v)
{
    return { { v["format"].toString(), v["id"].toString(), v["name"].toString(), v["maker"].toString(), v["version"].toString() }, { v["rate"], v["block"], v["window"] }, v["state"].toString(), v["find"], v["known"].toString(), v["knownFor"].toString(), v["knobs"] };
}

//==============================================================================
namespace
{
double seconds (clockid_t c) { timespec t; clock_gettime (c, &t); return (double) t.tv_sec + 1e-9 * (double) t.tv_nsec; }
double mine()   { return seconds (CLOCK_THREAD_CPUTIME_ID); }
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
                                bool there = false; for (auto* q : p->getParameters()) if (q->getName (100) == k.name.toString()) { q->setValue ((float) (double) k.value); there = true; }
                                if (! there) { error = "No knob called " + k.name.toString(); return {}; }
                            }
                        return p;
                    }
        }
    if (error.isEmpty()) error = "It couldn't be loaded";
    return {};
}

// A plug-in's window while it's being tested, with a line on top that says what it's doing there.
struct Told : juce::Component, juce::ComponentListener
{
    static constexpr int strip = 34;
    Told (juce::Component* c) : inside (c) { addAndMakeVisible (c); c->addComponentListener (this); fit(); }
    ~Told() override { inside->removeComponentListener (this); }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff36e3c8)); g.setColour (juce::Colour (0xff031524)); g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        g.drawFittedText ("Just measuring. Don't touch anything, this closes by itself.", getLocalBounds().removeFromTop (strip).reduced (8, 2), juce::Justification::centred, 2, 0.8f);
    }
    void componentMovedOrResized (juce::Component&, bool, bool resized) override { if (resized) fit(); }
    void fit() { inside->setTopLeftPosition (0, strip); setSize (inside->getWidth(), inside->getHeight() + strip); }
    std::unique_ptr<juce::Component> inside;
};

struct Shown : juce::DocumentWindow
{
    Shown (juce::AudioProcessor& p, const juce::String& title, std::function<void()> closed, bool testing = false) : DocumentWindow (title, juce::Colour (0xff031524), DocumentWindow::closeButton), onClose (std::move (closed))
    {
        setUsingNativeTitleBar (true); setAlwaysOnTop (testing);        // before the editor goes in, since it can remake the window
        auto* editor = p.createEditorAndMakeActive(); if (editor == nullptr) editor = new juce::GenericAudioProcessorEditor (p);
        if (testing) setContentOwned (new Told (editor), true); else { setContentOwned (editor, true); setResizable (editor->isResizable(), false); }
        centreWithSize (getWidth(), getHeight()); setVisible (true); toFront (true);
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

    //============================================================================== looking for the heaviest settings
    // Tries settings the way a person would who only watches the CPU: presets, everything up, random mixes, then every
    // knob in turn. It can miss the very worst mix, since there are far too many to try them all.
    struct Search
    {
        using Mix = std::vector<float>; struct Load { double head = 0, all = 0; };       // the CPU of the first moment, and of the whole try
        Meter& m; std::vector<juce::AudioProcessorParameter*> knobs; std::vector<std::vector<float>> choices; std::vector<bool> steps; std::vector<std::vector<size_t>> alike;
        Mix opening, best; std::vector<double> matters; Load most; int tried = 0; double until = juce::Time::getMillisecondCounterHiRes() + 60000;
        bool out() const { return m.threadShouldExit() || juce::Time::getMillisecondCounterHiRes() > until; }

        // Plug-ins get their settings on the message thread, as in a DAW, while no sound is going through.
        void set (const Mix& mix) { m.onMessageThread ([&] { for (size_t i = 0; i < knobs.size(); ++i) if (std::abs (knobs[i]->getValue() - mix[i]) > 1e-4f) knobs[i]->setValue (mix[i]); }); }
        // Switches only have a few places to stand, and halfway between two of them reads as the wrong one.
        Mix stepped (Mix mix) const
        {
            for (size_t i = 0; i < mix.size(); ++i) if (steps[i]) { float near = 2; for (float c : choices[i]) if (std::abs (c - mix[i]) <= std::abs (near - mix[i]) + 1e-4f) near = c; mix[i] = near; }
            return mix;
        }
        Mix now() { Mix mix; m.onMessageThread ([&] { for (auto* k : knobs) mix.push_back (k->getValue()); }); mix.resize (knobs.size()); return mix; }
        // How heavy the settings are now. The first moment is compared with the same moment of what they have to beat,
        // and most settings are clearly lighter by then, so the rest is only played for the ones that might win.
        double timed (double length)
        {
            const double all = everyone(), own = mine(), sound = m.fast (length, false), others = 100 * (everyone() - all - (mine() - own)) / length;
            for (int c = 0; c < m.sound.getNumChannels(); ++c) if (! std::isfinite (m.sound.getMagnitude (c, 0, m.job.setup.block)))
            { m.onMessageThread ([&] { m.plugin->releaseResources(); m.plugin->prepareToPlay (m.job.setup.rate, m.job.setup.block); }); return 0; }       // it blew up: start it afresh
            return sound + (others > 0.1 * sound ? others : 0);
        }
        Load load (double toBeat = 0)
        {
            ++tried; m.wait (8); m.transport.at = 0; m.fast (0.35, false);       // time for knobs to glide and for anything it loads on the side
            const double first = juce::jlimit (0.15, 0.4, 2.0 / juce::jmax (0.1, most.all)), rest = juce::jlimit (0.3, 2.0, 5.0 / juce::jmax (0.1, most.all));       // a heavy one shows it sooner
            Load l; l.head = timed (first); if (l.head < 0.95 * toBeat) return l;
            const double body = timed (rest); l.all = l.head > 0 && body > 0 ? (l.head * first + body * rest) / (first + rest) : 0; return l;
        }
        Load twice() { const auto a = load(), b = load(); return a.all < b.all ? a : b; }
        // Better only counts if it's better twice, since something else on the computer can make one try look heavy.
        bool attempt (const Mix& mix, double* effect = nullptr)
        {
            set (mix); auto l = load (most.head); if (effect != nullptr) *effect = juce::jmax (*effect, std::abs ((l.all > 0 ? l.all / most.all : l.head / juce::jmax (1e-9, most.head)) - 1));
            if (l.all < most.all * 1.03) return false; const auto again = load (most.head); if (again.all < l.all) l = again; if (l.all < most.all * 1.03) return false;
            most = l; best = mix; return true;
        }

        void run()
        {
            m.onMessageThread ([&]
            {
                std::map<juce::String, std::vector<size_t>> sets; const auto* bypass = m.plugin->getBypassParameter();
                for (auto* k : m.plugin->getParameters())
                {
                    const auto name = k->getName (100); const auto kind = (int) k->getCategory();
                    if (k == bypass || name.containsIgnoreCase ("bypass") || name.startsWith ("MIDI CC") || name.equalsIgnoreCase ("Program") || name.containsIgnoreCase ("preset") || ! k->isAutomatable() || kind >= (2 << 16)) continue;       // presets move all the other knobs, and get their own turn below; the last ones are meters
                    std::vector<float> c; const int places = k->getNumSteps(); const bool few = places >= 2 && places <= 9; steps.push_back (few); if (few) for (int i = 0; i < places; ++i) c.push_back ((float) i / (float) (places - 1)); else c = { 1, 0, 0.5f };
                    // The same knob on every band or section is worth turning on all of them at once.
                    const size_t i = knobs.size(); knobs.push_back (k); choices.push_back (c); sets["n " + name.removeCharacters ("0123456789")].push_back (i); if (name.containsChar (' ')) sets["w " + name.fromFirstOccurrenceOf (" ", false, false)].push_back (i);
                }
                for (auto& s : sets) if (s.second.size() > 1 && std::find (alike.begin(), alike.end(), s.second) == alike.end()) alike.push_back (s.second);
            });
            opening = now(); best = opening; most = twice(); if (knobs.empty()) return;

            std::vector<std::pair<double, Mix>> starts { { most.all, opening } }; double second = 0, second_head = 0; Load top = most;
            const auto start = [&] (Mix mix) { if (out()) return; mix = stepped (mix); set (mix); const auto l = load (second_head); if (l.all <= second) return; starts.push_back ({ l.all, mix });
                if (l.all > top.all) { second = top.all; second_head = top.head; top = l; } else { second = l.all; second_head = l.head; } };       // only the two heaviest are needed
            // An earlier search of this version gets a head start: only what it found is looked into further, and briefly.
            const auto told = juce::StringArray::fromTokens (m.job.known, " ", {}); const bool known = m.job.knownFor == m.result.version && told.size() == (int) knobs.size();
            if (known) { until = juce::Time::getMillisecondCounterHiRes() + 10000; Mix mix; for (auto& v : told) mix.push_back (v.getFloatValue()); start (mix); }
            const int presets = known ? 0 : juce::jmin (24, m.plugin->getNumPrograms()); if (presets > 1) { for (int i = 0; i < presets && ! out(); ++i) { m.onMessageThread ([&] { m.plugin->setCurrentProgram (i); }); m.wait (10); start (now()); } }
            if (! known) {
            start (Mix (knobs.size(), 1.0f)); start (Mix (knobs.size(), 0.5f));
            Mix on = opening; for (size_t i = 0; i < on.size(); ++i) if (choices[i].size() == 2) on[i] = 1; start (on);
            for (size_t i = 0; i < on.size(); ++i) if (choices[i].size() != 2) on[i] = 0.7f; start (on);
            std::mt19937 dice (7); for (int n = 0; n < 24; ++n) { Mix mix (knobs.size()); for (size_t i = 0; i < mix.size(); ++i) mix[i] = choices[i].size() == 2 && dice() % 3 != 0 ? 1.0f : choices[i][dice() % choices[i].size()]; start (mix); }
            }
            std::stable_sort (starts.begin(), starts.end(), [] (auto& a, auto& b) { return a.first > b.first; });

            // From the two heaviest, and from how it opens, turn everything one step at a time for as long as it helps.
            std::vector<bool> idle (knobs.size(), false);       // a knob that made no difference gets one look
            Mix winner = best; double record = most.all; if (starts.size() > 2) starts.resize (2); if (known) starts.resize (1); else starts.push_back ({ 0, opening });
            for (size_t n = 0; n < starts.size() && ! out(); ++n)
            {
                best = starts[n].second; set (best); most = twice(); const double from = juce::Time::getMillisecondCounterHiRes();
                // A second start that stays far behind isn't worth finishing.
                const auto out = [&] { return this->out() || (n > 0 && most.all < 0.9 * record && juce::Time::getMillisecondCounterHiRes() - from > 6000); };
                for (bool better = true; better && ! out();)
                {
                    better = false;                     for (auto& set : alike) for (float v : choices[set[0]]) { if (out()) break; Mix mix = best; for (auto i : set) mix[i] = v; if (mix != best) better |= attempt (mix); }
                    for (size_t i = 0; i < knobs.size() && ! out(); ++i)
                    {
                        if (idle[i]) continue; double effect = 0;
                        for (float v : choices[i]) { if (out()) break; if (std::abs (best[i] - v) > 1e-4f) { Mix mix = best; mix[i] = v; better |= attempt (mix, &effect); } }
                        idle[i] = effect < 0.04;
                    }
                }
                const bool same = n == 1 && most.all < record * 1.03; if (most.all > record) { record = most.all; winner = best; } if (same) break;       // two different starts ending up at the same place is good enough
            }
            best = winner; set (best); most = twice(); tidy(); set (best);
            m.onMessageThread ([&]
            {
                juce::StringArray t; std::vector<size_t> order (knobs.size()); std::iota (order.begin(), order.end(), (size_t) 0); std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return matters[a] > matters[b]; });       // what matters most first
                for (size_t i : order) if (std::abs (best[i] - opening[i]) > 1e-4f) { const auto v = knobs[i]->getCurrentValueAsText().trim(); t.add (knobs[i]->getName (60) + ": " + (v.isNotEmpty() ? v : juce::String (juce::roundToInt (100 * best[i])) + "%")); }
                const int more = t.size() - 12; if (more > 0) { t.removeRange (12, more); t.add ("and " + juce::String (more) + " more"); } m.result.how = t.joinIntoString (", ");
            });
            for (float v : winner) m.result.mix << juce::String (v, 4) << " "; m.result.mix = m.result.mix.trim();
            set (winner); m.result.tried = tried;       // the test itself is of the heaviest ones, before anything was put back
        }
        // Puts back every knob that made no difference, so what's left says what makes it heavy.
        void tidy()
        {
            std::vector<size_t> turned; matters.assign (knobs.size(), 0); for (size_t i = 0; i < knobs.size(); ++i) if (std::abs (best[i] - opening[i]) > 1e-4f) turned.push_back (i);
            end = juce::Time::getMillisecondCounterHiRes() + 5000; back (turned, 0.97 * most.all);
        }
        // Several at a time, and only one by one where that takes something off.
        void back (const std::vector<size_t>& some, double floor)
        {
            if (some.empty() || m.threadShouldExit() || juce::Time::getMillisecondCounterHiRes() > end) return;
            Mix mix = best; for (auto i : some) mix[i] = opening[i]; set (mix); const auto l = load (most.head); if (l.all >= floor && load (most.head).all >= floor) { best = mix; return; }
            if (some.size() == 1) { matters[some[0]] = 1 - (l.all > 0 ? l.all / most.all : l.head / juce::jmax (1e-9, most.head)); return; }
            const auto half = some.begin() + (std::ptrdiff_t) some.size() / 2; back ({ some.begin(), half }, floor); back ({ half, some.end() }, floor);
        }
        double end = 0;
    };

    void run() override
    {
        juce::ScopedNoDenormals quick; song = compose (job.setup.rate); transport.rate = job.setup.rate;
        if (! onMessageThread ([this]
        {
            plugin = load (job, result.error); if (plugin == nullptr) return;
            plugin->setPlayHead (&transport); plugin->setRateAndBufferSizeDetails (job.setup.rate, job.setup.block); plugin->prepareToPlay (job.setup.rate, job.setup.block);
            const auto d = plugin->getPluginDescription(); result.name = d.name; result.maker = d.manufacturerName; result.version = d.version; result.delay = plugin->getLatencySamples();
        })) return;
        if (plugin == nullptr) return finish();
        sound.setSize (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), job.setup.block);
        wait (300);         // some finish loading on their own time

        if (job.find) Search { *this }.run();

        // Five passes over the same ten seconds. The middle average counts. A moment is only as bad as its best pass,
        // because the plug-in's own busy moments come back every time and the computer's don't.
        // A pass is a whole number of 16384 samples, so work a plug-in only does every so often lands on the same buffers each time.
        std::vector<double> passes, each; const double pass = std::ceil (10 * job.setup.rate / 16384) * 16384 / job.setup.rate - 1e-6;
        fast (2, false); const double all = everyone(), own = mine();
        const int count = job.find ? 3 : 5; for (int i = 0; i < count; ++i) { transport.at = 0; passes.push_back (fast (pass, false, &each)); }
        std::sort (passes.begin(), passes.end()); result.sound = passes[(size_t) count / 2];
        // Threads a plug-in works with on the side work harder when the music goes by faster. Timers don't, so they hardly show here.
        const double helpers = 100 * (everyone() - all - (mine() - own)) / (count * pass); if (helpers > 0.02 * result.sound) result.sound += helpers;
        result.worst = 100 * *std::max_element (each.begin(), each.end()) / (job.setup.block / job.setup.rate);

        const auto closed = paced (2.5); result.live = closed.call;
        if (job.setup.window)
        {
            if (! onMessageThread ([this] { shown = std::make_unique<Shown> (*plugin, "Testing " + plugin->getName(), [] {}, true); })) return;
            paced (1.2);        // the first picture is always extra work
            result.drawing = juce::jmax (0.0, paced (3).others - closed.others);
            if (! onMessageThread ([this] { shown = nullptr; })) return;
        }
        if (! job.find) fast (15, true), result.silent = fast (3, true);        // long enough for most echoes and reverbs to die away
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

std::unique_ptr<juce::DocumentWindow> adjust (const Job& job, std::function<void (juce::String, juce::String)> done)
{
    juce::String error; auto p = load (job, error); if (p == nullptr) { done ({}, error); return {}; }
    p->prepareToPlay (job.setup.rate, job.setup.block); return std::make_unique<Adjuster> (std::move (p), std::move (done));
}
