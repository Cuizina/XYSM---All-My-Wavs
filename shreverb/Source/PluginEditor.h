#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Light.h"
#include "PluginProcessor.h"
#include "Secret.h"

struct Look : juce::LookAndFeel_V4
{
    Look();
    static juce::Font font (float size);
    juce::Font getPopupMenuFont() override { return font (15); }
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawCornerResizer (juce::Graphics&, int w, int h, bool over, bool dragging) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int> mouse, juce::Rectangle<int> area) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
};

// A knob's pointer, name and value. The knob itself is part of the picture behind it.
struct Knob : juce::Slider
{
    Knob (const juce::String& name, const juce::String& hint, float radius);      // no radius: a vertical dial
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void place (float centreX, float centreY);
    const float radius; float rise = 1, dim = 1;         // how far it has come out of the surface, and less than 1 while its reverb is off
};

// Anything that is on or off: the three dots on the tabs, Dry, Drone and what Duck listens to.
struct Switch : juce::Button
{
    enum Kind { dot, pill, chip, big };
    Switch (Kind, const juce::String& name, const juce::String& hint);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    const Kind kind; juce::Colour ink;
};

class ShReverbEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int usual = 1125, narrowest = 750, widest = 2250;

    explicit ShReverbEditor (ShReverbProcessor&);
    ~ShReverbEditor() override;
    void paint (juce::Graphics& g) override { seen.start = juce::Time::getMillisecondCounterHiRes(); g.fillAll (juce::Colours::black); }
    void paintOverChildren (juce::Graphics&) override { seen.work += juce::Time::getMillisecondCounterHiRes() - seen.start; ++seen.paints; }
    void resized() override;

    void show (int tab);
    void pick (int tab) { show (tab); step(); }      // the knobs and the picture behind them change together
    bool prepare (double milliseconds);         // the other tabs' pictures, so they're there the moment they're picked. True once they are
    void step();        // brings the picture up to date. Public for the tests

    ShReverbProcessor& proc;
    Look look;
    Light light;
    Scene scene;
    static constexpr double revealTime = 4;         // seconds, from the code to everything standing
    std::function<double()> clock { [] { return juce::Time::getMillisecondCounterHiRes() * 0.001; } };      // the tests have their own
    bool isRevealing() const { return revealing && ! risen[proc.tab]; }
    struct { int paints = 0, pictures = 0; double work = 0, start = 0; } seen;      // how often the window was drawn and how long that took, in ms. For the tests

private:
    struct Page : juce::Component { explicit Page (ShReverbEditor& e) : owner (e) { setOpaque (true); } void paint (juce::Graphics&) override; ShReverbEditor& owner; } page { *this };
    struct Tab : juce::Component, juce::SettableTooltipClient { void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override { if (pick) pick(); } void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); } std::function<void()> pick; juce::String name; bool front = false; } tabs[3];
    struct PresetBar : juce::Component, juce::SettableTooltipClient { explicit PresetBar (ShReverbEditor& e) : owner (e) {} void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void move (int by); void menu(); ShReverbEditor& owner; juce::String shown; } presetBar { *this };

    struct RoomKnobs { std::vector<std::unique_ptr<Knob>> all; };
    Knob& add (int room, const juce::String& id, const juce::String& name, const juce::String& hint, float radius = Plan::knobR);
    Knob* dials[3][3] {}; Knob* cuts[3][2] {}; float rise[3] { -1, -1, -1 };
    // The hidden controls: Low Cut, High Cut and Drone come out of the surface once somebody finds the code.
    CodeWatcher watcher; bool revealing = false, stepping = false, risen[3] { true, true, true }, inUse[3][3] {}; double began[3] { -1, -1, -1 };
    struct { bool on = false; double since = 0; CodeWatcher::Values home {}, last {}; std::array<bool, CodeWatcher::size> held {}; } goingBack;
    juce::RangedAudioParameter* codeKnob (size_t i) const { return proc.apvts.getParameter (ID::of ((int) i / 2, i % 2 == 0 ? ID::size : ID::mix)); }
    CodeWatcher::Values codeValues() const { CodeWatcher::Values v; for (size_t i = 0; i < v.size(); ++i) v[i] = codeKnob (i)->getValue(); return v; }
    void lookForCode(); void goBack (double seconds); void lift(); std::array<float, 3> heights (int tab); Scene sceneOf (int tab);
    void follow (juce::Component&);
    juce::ParameterID idOf (const juce::String& s) const { return { s, 1 }; }

    RoomKnobs rooms[3];
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> turns;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> clicks;
    std::unique_ptr<Switch> on[3], dry, drone, duckDry, duckReverbs;
    std::unique_ptr<juce::TooltipWindow> hints;
    void timerCallback() override;
    std::unique_ptr<juce::VBlankAttachment> frames;        // the secret scene keeps pace with the screen
    double drawnAt = 0, resizedAt = 0; bool wasOn = true, droneWas = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShReverbEditor)
};
