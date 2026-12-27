#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

using Rect = juce::Rectangle<float>;

namespace Look
{
    // Deep navy, teal glass, mint light. Names in the light blue of the ceiling tags.
    const juce::Colour window { 0xff031524 }, well { 0xff011a22 }, button { 0xff0a3046 }, line { 0xff2f7488 }, grid { 0xff0b3239 },
        quiet { 0xffcfe6ee }, words { 0xfff4fcfe }, bright { 0xfff2ffff }, off { 0xff64899a }, ink { 0xff02161c },
        name { 0xffbdf4f1 }, wave { 0xff005a5e }, change { 0xff62ffe9 }, faint { 0xff04474c }, edge { 0xff8fdde6 }, mint { 0xff36e2c8 };
    juce::Font font (float height);
}

// What the panels draw: a few seconds of levels, newest first.
struct History
{
    struct Slice { float lifted = 0, limited = 0, reduction = 1; };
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

struct FlatButton : juce::Button
{
    enum Kind { power, headphones };
    FlatButton (const juce::String& name, Kind);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    const Kind kind;
    bool lit = true;
};

// The card that explains a panel, or the headphones.
struct InfoCard : juce::Component
{
    static constexpr int difference = 2;      // instead of a panel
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

// Round, with headphones on it. Resting the mouse on it for a moment brings up a card that says what it does.
struct ListenButton : FlatButton, private juce::Timer
{
    ListenButton() : FlatButton ("Hear the difference", headphones) {}
    void mouseEnter (const juce::MouseEvent& e) override { FlatButton::mouseEnter (e); startTimer (700); }
    void mouseExit (const juce::MouseEvent& e) override { FlatButton::mouseExit (e); stopTimer(); card.setVisible (false); }
    void timerCallback() override { stopTimer(); card.setVisible (true); card.toFront (false); }
    InfoCard card { InfoCard::difference };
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
    FlatButton power;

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
    void widen (float to);
    void fold (bool away);

    static constexpr int left = 78, height = 770;
    static constexpr float floorY = 670.0f, unit = 420.0f;      // silence, and full scale above it
    const int which;
    const int inset;                 // room for the big slider on Lift, a gap on Limit
    InfoCard card;                   // sits on the page, since it can be wider than the panel
    StageHead head;                  // so does this
    Rect graph() const { return { (float) inset, 150, (float) (getWidth() - inset), 520 }; }

private:
    friend struct StageHead;
    enum Part { none, edge, scale };
    Part partAt (juce::Point<int>) const;
    void setHot (Part);
    float clear() const { return shown.open[which] * juce::jlimit (0.0f, 1.0f, (graph().getWidth() - 130) / 40); }      // the words and slider under the graph
    // The character slider never gets longer than it is at the usual width. It starts at the left edge of the graph.
    int extra() const { return std::max (0, getWidth() - (int) LowkeyProcessor::usual[which]); }
    float levelY (float level) const { return floorY - unit * level; }
    float value (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }

    LowkeyProcessor& proc;
    History& history;
    Layout& shown;
    juce::Component shaft;           // the big slider moves in here, so it goes out of sight behind the name
    std::unique_ptr<Fader> amount, feel, ceiling;
    InfoMark info;
    Part hot = none, grabbed = none;
    int grabbedAt = 0;
    bool moved = false;              // far enough to be a drag and not a click
    float widthThen = 0, stretchThen = 1, reading = 0;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> sliders;
    juce::AudioProcessorValueTreeState::ButtonAttachment powerAttachment;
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

struct MeterView : juce::Component
{
    explicit MeterView (LowkeyProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { proc.restartLoudness(); }
    LowkeyProcessor& proc;
    float louder = 0;                // what the box says
};

class LowkeyEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int designWidth = 1178, designHeight = 800;

    explicit LowkeyEditor (LowkeyProcessor&);
    ~LowkeyEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void step (double seconds);         // brings everything up to date. Public for tests.
    juce::Component page;
    ListenButton listen;

private:
    struct Backdrop : juce::Component { void paint (juce::Graphics&) override; };       // drawn once, then kept as a picture
    void timerCallback() override;

    LowkeyProcessor& proc;
    History history;
    Layout shown;
    juce::SharedResourcePointer<FlatLook> look;
    Backdrop backdrop;
    GainView input, output;

public:
    StageView lift, limit;
    MeterView meter;

private:
    juce::AudioProcessorValueTreeState::ButtonAttachment listenAttachment;
    double lastTime = 0, sinceReading = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowkeyEditor)
};
