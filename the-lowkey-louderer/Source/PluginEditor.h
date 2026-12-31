#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Quick.h"

using Rect = juce::Rectangle<float>;

namespace Look
{
    // Deep navy, teal glass, mint light. Names in the light blue of the ceiling tags.
    const juce::Colour window { 0xff031524 }, well { 0xff011a22 }, button { 0xff0a3046 }, line { 0xff2f7488 }, grid { 0xff0b3239 },
        quiet { 0xffcfe6ee }, words { 0xfff4fcfe }, bright { 0xfff2ffff }, off { 0xff64899a }, ink { 0xff02161c },
        name { 0xffbdf4f1 }, wave { 0xff005a5e }, change { 0xff62ffe9 }, faint { 0xff04474c }, red { 0xffff4f5e }, edge { 0xff8fdde6 }, mint { 0xff36e2c8 };
    juce::Font font (float height);
}

// What the panels draw: a few seconds of levels, newest first.
struct History
{
    struct Slice { float lifted = 0, pushed = 0, limited = 0, reduction = 1; };
    void add (const Column&);
    // The highest levels in one group of `size` slices. Groups start at fixed slices, so a wave keeps its shape as it moves.
    Slice group (juce::int64 which, int size) const;
    std::array<Slice, 4096> slices;
    juce::int64 newest = 4096;       // counts up from here
    double position = 4096;          // glides after `newest`, so the wave drifts evenly
    std::array<float, 480> lifts {}; // three seconds of what Lift did, in dB
};

struct FlatLook : juce::LookAndFeel_V4
{
    juce::Slider::SliderLayout getSliderLayout (juce::Slider&) override;
    void drawCornerResizer (juce::Graphics&, int w, int h, bool over, bool dragging) override;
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

struct PowerButton : juce::Button
{
    explicit PowerButton (const juce::String& name);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    bool lit = true;
};

// The card that explains a panel.
struct InfoCard : juce::Component
{
    explicit InfoCard (int which);
    void paint (juce::Graphics&) override;
    const int which;
};

// A small "i". Its card shows while the mouse is on it.
struct InfoMark : juce::Component
{
    explicit InfoMark (InfoCard& c) : card (c) { setTitle ("What this slider does"); }
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { card.setVisible (true); card.toFront (false); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { card.setVisible (false); repaint(); }
    InfoCard& card;
};

// What is on the screen while panels glide to a new width and graphs slide in or out.
struct Layout { float width[2] = { LowkeyProcessor::usual[0], LowkeyProcessor::usual[1] }, open[2] = { 1, 1 }; };       // open: 1 is all there, 0 put away

struct StageView;

// The top of a panel: its name, an arrow and the power button. A click on the name puts the graph and slider away or
// brings them back. Both heads share one row, so a graph can go under the head of a panel that is put away.
struct StageHead : juce::Component
{
    explicit StageHead (StageView&);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { point (overName (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override { point (false); }
    int least() const { return titleSize + 46; }        // the name with the power button right beside it
    void place (int x, int width);

    static constexpr int top = 84;
    PowerButton power;

private:
    bool overName (juce::Point<int> p) const { return p.y >= 10 && p.y < 54 && p.x >= 0 && p.x < titleSize; }
    void point (bool over);
    StageView& stage;
    const int titleSize;
    bool hot = false;
};

// One panel: its slider, graph, and everything around it. The space of a graph that is put away stays until a click on
// the edge of the other graph takes it. Dragging the edge between the graphs widens one and narrows the other. Dragging
// the scale on a graph's left up or down makes the wave longer or shorter. A double-click on either puts it back.
struct StageView : juce::Component
{
    StageView (int which, LowkeyProcessor&, History&, Layout&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { setHot (partAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override { if (! isMouseButtonDown()) setHot (none); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void resized() override;
    void refresh (bool readings);
    bool isOn() const;
    std::unique_ptr<Fader> amount, ceiling;       // the slider on the left, and the tag on Limit's line
    void widen (float to);
    void fold (bool away);

    static constexpr int left = 78, height = 770;
    static constexpr float floorY = 670.0f, unit = 420.0f;      // silence, and full scale above it
    const int which;
    const int inset, middle;         // room for the slider on the left of the graph, and where its middle is
    InfoCard card;                   // sits on the page, since it can be wider than the panel
    StageHead head;                  // so does this
    float clear() const { return shown.open[which] * juce::jlimit (0.0f, 1.0f, (graph().getWidth() - 130) / 40); }      // the words under the graph
    Rect graph() const { return { (float) inset, 150, (float) (getWidth() - inset), 520 }; }

private:
    friend struct StageHead;
    enum Part { none, edge, scale };
    Part partAt (juce::Point<int>) const;
    void setHot (Part);
    float levelY (float level) const { return floorY - unit * level; }
    int marksOn (Rect graph, float (&marks)[24]) const;
    void drawBehind (juce::Graphics&, Rect graph) const;
    void drawInFront (juce::Graphics&, Rect graph, bool busy, float stretch) const;
    void drawWave (Rect graph, float stretch);
    Quick quick; Quick::Edge lifted, held, back;
    std::vector<juce::uint8> mask; std::vector<History::Slice> points;
    std::vector<std::vector<juce::uint32>> shades; float shadeRoof = 0;
    float value (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }

    LowkeyProcessor& proc;
    History& history;
    Layout& shown;
    juce::Component shaft;           // the slider moves in here, so it goes out of sight behind the name
    Part hot = none, grabbed = none;
    int grabbedAt = 0;
    bool moved = false;              // far enough to be a drag and not a click
    float widthThen = 0, stretchThen = 1, reading = 0;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> sliders;
    juce::AudioProcessorValueTreeState::ButtonAttachment powerAttachment;
};

// The character of Lift and Limit, from Soft to Hard. It sits under both graphs, with its middle on the line between them.
struct FeelView : juce::Component
{
    FeelView (LowkeyProcessor&, InfoCard&);
    void paint (juce::Graphics&) override;
    // The middle of the slider is the middle of this.
    static constexpr int track = 214, toLeft = track / 2 + 35, toRight = track / 2 + 76;
    Fader slider;
    InfoMark info;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

// Input goes up or down before anything else. Output goes down after everything else.
struct GainView : juce::Component
{
    GainView (LowkeyProcessor&, const char* id, const juce::String& name);
    void paint (juce::Graphics&) override;
    const juce::String name;
    Fader gain;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

// How much louder everything is than it came in, over the last three seconds.
struct LouderView : juce::Component
{
    LouderView() { setTitle ("dB louder"); }
    void paint (juce::Graphics&) override;
    float value = 0;
};

// The peaks that leave the plug-in. The light on top turns red when one goes over 0 dB and stays on until a click.
struct PeakView : juce::Component
{
    explicit PeakView (LowkeyProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { proc.restartPeak(); }
    void step (double seconds);
    LowkeyProcessor& proc;
    juce::String seen;
    float shown = 0;                 // jumps up with the level and falls back evenly
};

class LowkeyEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int designWidth = 1106, designHeight = 800;

    explicit LowkeyEditor (LowkeyProcessor&);
    ~LowkeyEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void step (double seconds);         // brings everything up to date. Public for tests.
    juce::Component page;

private:
    struct Backdrop : juce::Component { void paint (juce::Graphics&) override; };       // drawn once, then kept as a picture
    void timerCallback() override;

    LowkeyProcessor& proc;
    History history;
    Layout shown;
    juce::SharedResourcePointer<FlatLook> look;
    Backdrop backdrop;

public:
    GainView input, output;
    StageView lift, limit;
    FeelView feel;
    InfoMark liftInfo;
    LouderView louder;
    PeakView peak;

private:
    double lastTime = 0, sinceReading = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowkeyEditor)
};
