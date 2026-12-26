#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

using Rect = juce::Rectangle<float>;

namespace Look
{
    const juce::Colour window { 0xff1e2329 }, well { 0xff15191e }, groove { 0xff12161a }, button { 0xff262c33 },
        line { 0xff4a525c }, grid { 0xff232930 }, quiet { 0xffa3adb8 }, words { 0xffeef2f5 }, bright { 0xffdfe6ec },
        wave { 0xff55626f }, change { 0xfff0e3a1 }, pale { 0xffd8cd96 }, faint { 0xff2b333b }, cap { 0xffb9c6d3 }, bar { 0xff8fa1b3 };
    juce::Font font (float height);
}

// What the panels draw: a few seconds of levels, newest first.
struct History
{
    struct Slice { float in[3] = {}, out[3] = {}, reduction = 1; };     // Inflate, Clip, Limit
    void add (const Column&);
    const Slice& ago (int n) const { return slices[(size_t) ((newest - n) & 1023)]; }
    std::array<Slice, 1024> slices;
    int newest = 0;
    double position = 0;             // glides after `newest`, so the wave drifts evenly
};

struct FlatLook : juce::LookAndFeel_V4
{
    juce::Slider::SliderLayout getSliderLayout (juce::Slider&) override;
};

// A slider that goes up and down, drawn like a mixer fader, a tag on the graph or a thin line.
struct Fader : juce::Slider
{
    enum Kind { big, small, ceiling, feel };
    Fader (Kind, const juce::String& name);
    void paint (juce::Graphics&) override;
    double valueToProportionOfLength (double) override;
    double proportionOfLengthToValue (double) override;
    bool hitTest (int x, int y) override;
    ~Fader() override { setLookAndFeel (nullptr); }
    juce::SharedResourcePointer<FlatLook> look;
    const Kind kind;
    bool lit = true;
};

struct FlatButton : juce::Button
{
    FlatButton (const juce::String& words, bool power);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    const bool power;
    bool lit = true;
};

// A small "i". The card beside it explains both ends of a character slider while the mouse is on it.
struct InfoCard : juce::Component
{
    explicit InfoCard (int stage);
    void paint (juce::Graphics&) override;
    const int stage;
};
struct InfoMark : juce::Component
{
    explicit InfoMark (InfoCard& c) : card (c) { setTitle ("What this slider does"); }
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { card.setVisible (true); card.toFront (false); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { card.setVisible (false); repaint(); }
    InfoCard& card;
};

// One panel: its slider, name, graph, and everything around it. Inflate and Clip are dragged by the name.
// Dragging the edge of a graph widens its panel and narrows the others. Dragging the scale on its
// left up or down zooms. A double-click on either puts it back.
struct StageView : juce::Component
{
    StageView (int which, MakeLouderProcessor&, History&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { if (! isMouseButtonDown()) setHot (none); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void resized() override;
    void refresh (bool readings);
    bool isOn() const;
    int homeX() const;
    int homeWidth() const { return homeX (slot() + 1) - homeX(); }
    void widen (float by, const float (&from)[3]);

    static constexpr int left = 90, height = 770;
    static constexpr float floorY = 670.0f, unit = 420.0f;      // silence, and full scale above it
    const int which;
    bool dragging = false;
    void showInfo() { card.setVisible (true); card.toFront (false); }     // for the test pictures
    InfoCard card;                   // sits on the page, since it can be wider than the panel

private:
    enum Part { none, name, leftEdge, rightEdge, scale };
    Part partAt (juce::Point<int>) const;
    void setHot (Part);
    int slot() const;                // 0 to 2 from the left
    int homeX (int slot) const;
    Rect graph() const { return { 92, 150, (float) getWidth() - 92, 520 }; }
    bool narrow() const { return getWidth() < 322; }
    float levelY (float level) const;
    void setOrder (bool clipFirst);
    float value (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }

    MakeLouderProcessor& proc;
    History& history;
    Fader amount, feel, ceiling;
    FlatButton power;
    InfoMark info;
    Part hot = none, grabbed = none;
    int grabbedAt = 0;
    float widthsThen[3] = {}, zoomThen = 1;
    float reading = 0;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> sliders;
    juce::AudioProcessorValueTreeState::ButtonAttachment powerAttachment;
    FlatButton protect { "Protect 808", false };        // on Clip only
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> protectAttachment;
};

// Input goes up or down before anything else. Output goes down after everything else.
struct GainView : juce::Component
{
    GainView (MakeLouderProcessor&, const char* id, const juce::String& name);
    void paint (juce::Graphics&) override;
    const juce::String name;
    Fader gain;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

struct MeterView : juce::Component
{
    explicit MeterView (MakeLouderProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { proc.restartLoudness(); }
    MakeLouderProcessor& proc;
};

class MakeLouderEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int designWidth = 1394, designHeight = 800;

    explicit MakeLouderEditor (MakeLouderProcessor&);
    ~MakeLouderEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void showInfo() { inflate.showInfo(); clip.showInfo(); limit.showInfo(); }
    void step (double seconds);         // brings everything up to date. Public for tests.

private:
    struct Page : juce::Component { void paint (juce::Graphics&) override; };
    void timerCallback() override;

    MakeLouderProcessor& proc;
    History history;
    Page page;
    GainView input, output;
    StageView inflate, clip, limit;
    MeterView meter;
    FlatButton difference { "Hear the difference", false }, bypass { "Bypass at same loudness", false };
    juce::AudioProcessorValueTreeState::ButtonAttachment differenceAttachment, bypassAttachment;
    double lastTime = 0, sinceReading = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MakeLouderEditor)
};
