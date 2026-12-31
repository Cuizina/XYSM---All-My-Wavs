#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

// One installed plug-in. The id is what JUCE needs to load it.
struct Installed
{
    juce::String format, id, name, maker, version;
    bool operator== (const Installed& o) const { return format == o.format && id == o.id; }
};
std::vector<Installed> findInstalled();      // looks them up without loading any of them

struct Setup { double rate = 48000; int block = 512; bool window = true; };

// Every number is a share of one CPU core, in percent.
struct Result
{
    double sound = 0,       // the music playing, windows closed, helper threads included
           worst = 0,       // the busiest single buffer, against the time there is for it
           silent = 0,      // still loaded, nothing playing
           drawing = -1,    // what having its window open adds; -1 if that wasn't tested
           live = 0;        // the audio thread alone when it runs at real speed, the way a DAW does
    int delay = 0;          // samples
    juce::String name, maker, version, error;
    juce::String how;       // after a search for the heaviest settings: which ones they were
    juce::String mix;       // where every knob was, to start from there next time
    int tried = 0;          // and how many were tried
    juce::var toVar() const; static Result fromVar (const juce::var&);
};

// A plug-in is always loaded in a second copy of this app, so one that crashes or hangs doesn't
// take the window with it, and the CPU used by that copy is the plug-in's alone.
struct Job
{
    Installed plugin; Setup setup; juce::String state;       // state: base64, empty for how it opens
    bool find = false;           // look for the heaviest settings first, then measure those
    juce::String known, knownFor;       // the mix that an earlier search found, and the version of the plug-in it was for
    juce::var knobs;             // for checks: { "name": 0 to 1 }, set after loading
    juce::var toVar() const; static Job fromVar (const juce::var&);
};
std::unique_ptr<juce::Thread> measure (const Job&, std::function<void (Result)> done);       // done comes on the message thread
std::unique_ptr<juce::DocumentWindow> adjust (const Job&, std::function<void (juce::String state, juce::String error)> done);

std::unique_ptr<juce::Component> createChecker();
bool drawExample (const juce::File&, bool filled);        // a picture of the window, for checks
