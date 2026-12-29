#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Light.h"
#include "PluginProcessor.h"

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
    Knob (const juce::String& name, const juce::String& hint, float radius);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void place (float centreX, float centreY);
    const float radius; float dot = -1;         // the little light next to Duck: how strongly it's being held down
};

// Anything that is on or off: the three dots on the tabs, Dry, Drone and what Duck listens to.
struct Switch : juce::Button
{
    enum Kind { dot, pill, chip, big };
    Switch (Kind, const juce::String& name, const juce::String& hint);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    const Kind kind; juce::Colour ink;
};

class ShReverbEditor : public juce::AudioProcessorEditor
{
public:
    static constexpr int usual = 1125, narrowest = 750, widest = 2250;

    explicit ShReverbEditor (ShReverbProcessor&);
    ~ShReverbEditor() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override;

    void show (int tab);
    void step (float seconds, bool settle = false);     // brings the picture up to date. Public for the tests

    ShReverbProcessor& proc;
    Look look;
    Light light;
    Scene scene;

private:
    struct Page : juce::Component { explicit Page (ShReverbEditor& e) : owner (e) { setOpaque (true); } void paint (juce::Graphics&) override; ShReverbEditor& owner; } page { *this };
    struct Tab : juce::Component, juce::SettableTooltipClient { void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override { if (pick) pick(); } void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); } std::function<void()> pick; juce::String name; bool front = false; } tabs[3];
    struct PresetBar : juce::Component, juce::SettableTooltipClient { explicit PresetBar (ShReverbEditor& e) : owner (e) {} void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void move (int by); void menu(); ShReverbEditor& owner; juce::String shown; } presetBar { *this };

    struct RoomKnobs { std::vector<std::unique_ptr<Knob>> all; };
    Knob& add (int room, const juce::String& id, const juce::String& name, const juce::String& hint, float radius = Plan::knobR);
    void follow (juce::Component&);
    juce::ParameterID idOf (const juce::String& s) const { return { s, 1 }; }

    RoomKnobs rooms[3]; Knob* ducks[3] {};
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> turns;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> clicks;
    std::unique_ptr<Switch> on[3], dry, sidechain, drone, duckDry, duckReverbs;
    std::unique_ptr<juce::TooltipWindow> hints; std::unique_ptr<juce::VBlankAttachment> frames;
    double last = 0; float phase = 0, awake = 0, held[3] {}, lit[3] { 1, 0, 0 }, since = 0, scale = 0; bool wasOn = true, droneWas = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShReverbEditor)
};
