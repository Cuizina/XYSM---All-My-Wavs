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
        name { 0xffbdf4f1 }, wave { 0xff005a5e }, change { 0xff62ffe9 }, faint { 0xff04474c }, edge { 0xff8fdde6 }, mint { 0xff36e2c8 };
    juce::Font font (float height);
}

// What the panels draw: a few seconds of levels, newest first.
struct History
{
    struct Slice { float in[3] = {}, out[3] = {}, reduction = 1; };     // Inflate, Clip, Limit
    void add (const Column&);
    // The highest levels in one group of `size` slices. Groups start at fixed slices, so a wave keeps its shape as it moves.
    Slice group (juce::int64 which, int size) const;
    std::array<Slice, 4096> slices;
    juce::int64 newest = 4096;       // counts up from here
    double position = 4096;          // glides after `newest`, so the wave drifts evenly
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
    enum Kind { words, power, headphones };
    FlatButton (const juce::String& name, Kind);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    const Kind kind;
    bool lit = true;
};

// A small "i". The card beside it explains both ends of a character slider while the mouse is on it.
struct InfoCard : juce::Component
{
    static constexpr int difference = 3, oversampling = 4;      // instead of a stage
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

// Round, with headphones on it. Resting the mouse on it for a moment brings up a card that says what it does.
struct ListenButton : FlatButton, private juce::Timer
{
    ListenButton() : FlatButton ("Hear the difference", headphones) {}
    void mouseEnter (const juce::MouseEvent& e) override { FlatButton::mouseEnter (e); startTimer (700); }
    void mouseExit (const juce::MouseEvent& e) override { FlatButton::mouseExit (e); stopTimer(); card.setVisible (false); }
    void timerCallback() override { stopTimer(); card.setVisible (true); card.toFront (false); }
    InfoCard card { InfoCard::difference };
};

// Off, 4x, 8x and 16x in a row. Resting the mouse on it for a moment brings up a card.
struct OversamplingBox : juce::Component, private juce::Timer
{
    explicit OversamplingBox (MakeLouderProcessor&);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override { point (at (e.getPosition())); if (hot >= 0 && ! card.isVisible() && ! isTimerRunning()) startTimer (400); }
    void mouseExit (const juce::MouseEvent&) override { point (-1); stopTimer(); card.setVisible (false); }
    void mouseDown (const juce::MouseEvent&) override;
    void refresh() { const int now = juce::roundToInt (value->load()); if (now != shown) { shown = now; repaint(); } }
    static constexpr int label = 114, each = 42;        // widths
    InfoCard card { InfoCard::oversampling };

private:
    int at (juce::Point<int> p) const { return p.x < label ? -1 : juce::jmin (3, (p.x - label) / each); }
    void point (int which) { if (which != hot) { hot = which; setMouseCursor (which >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint(); } if (which < 0) { stopTimer(); card.setVisible (false); } }
    void timerCallback() override { stopTimer(); card.setVisible (true); card.toFront (false); }
    MakeLouderProcessor& proc; std::atomic<float>* value; int shown = -1, hot = -1;
};

// What is on the screen while panels glide to a new width and graphs slide in or out.
struct Layout { float width[3] = { 360, 360, 360 }, open[3] = { 1, 1, 1 }; };       // open: 1 is all there, 0 put away

struct StageView;

// The top of a panel: its name, an arrow and the power button, and Protect 808 on Clip. A click on the name puts the graph
// and slider away or brings them back. Inflate and Clip are dragged by it. All heads share one row, so the graphs can
// go under the heads of panels that are put away.
struct StageHead : juce::Component
{
    struct Piece { float x, size; StageHead* head; };           // where it would like to be, on the page
    StageHead (StageView&, const juce::String& name);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { point (overName (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override { if (! isMouseButtonDown()) point (false); }
    void addPieces (std::vector<Piece>&);       // from left to right
    void place (const std::vector<Piece>&);

    int nameX() const { return getX() + titleAt + lead; }
    static constexpr int top = 84, gap = 13;     // a little air after each power button
    FlatButton power, protect { "Protect 808", FlatButton::words };

private:
    enum Kind { title, before, after, button };
    bool overName (juce::Point<int> p) const { return p.y >= 10 && p.y < 54 && p.x >= titleAt && p.x < titleAt + titleSize; }
    void point (bool over);
    float way() const;              // how far a drag goes to get past the other panel
    StageView& stage;
    std::vector<Kind> kinds;
    int titleAt = 0, titleSize = 0, lead = 0;
    bool hot = false, pressed = false, moved = false;
    juce::Point<int> grabbedAt;
    int homeThen = 0;
    float startThen = 0;
};

// One panel: its slider, graph, and everything around it. The space of a graph that is put away stays until a click on the edge of another graph takes it.
// Dragging the edge of a graph widens its panel and narrows the others. Dragging the scale on its
// left up or down makes the wave longer or shorter. A double-click on either puts it back.
struct StageView : juce::Component
{
    StageView (int which, MakeLouderProcessor&, History&, Layout&);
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
    float added() const;             // the gain this panel adds, as its own number shows it. 0 when off
    int homeX() const;
    int homeWidth() const { return homeX (slot() + 1) - homeX(); }
    int slot() const;                // 0 to 2 from the left
    void widen (float by, const float (&from)[3]);
    void pull (bool leftSide, float by, const float (&from)[3]);
    void fold (bool away);

    static constexpr int left = 78, height = 770;
    static constexpr float floorY = 670.0f, unit = 420.0f;      // silence, and full scale above it
    const int which;
    bool dragging = false;
    void showInfo() { card.setVisible (true); card.toFront (false); }     // for the test pictures
    InfoCard card;                   // sits on the page, since it can be wider than the panel
    StageHead head;                  // so does this

private:
    friend struct StageHead;
    enum Part { none, leftEdge, rightEdge, scale };
    Part partAt (juce::Point<int>) const;
    void setHot (Part);
    int homeX (int slot) const;
    int at (int s) const { return s == 2 ? 2 : (value (ParamIDs::clipFirst) > 0.5f) ? 1 - s : s; }      // the panel in a slot
    Rect graph() const { return { 92, 150, (float) getWidth() - 92, 520 }; }
    float clear() const { return shown.open[which] * juce::jlimit (0.0f, 1.0f, ((float) getWidth() - 222) / 40); }      // the words and slider under the graph
    // The character slider never gets longer than it is at equal widths. It starts at the left
    // edge of the graph, and this is what it leaves free on the right.
    int beside() const { return which == 2 ? 62 : 50; }         // room for a word at each end
    int extra() const { return std::max (0, narrow() ? getWidth() - 120 - (244 - 2 * beside()) : getWidth() - 360); }
    bool narrow() const { return getWidth() < 322; }
    float levelY (float level) const;
    int marksOn (Rect graph, float (&marks)[24]) const;
    void drawBehind (juce::Graphics&, Rect graph) const;
    void drawInFront (juce::Graphics&, Rect graph, bool busy, float stretch) const;
    void drawWave (Rect graph, float stretch, float roof);
    Quick quick; Quick::Edge in, out, held;
    std::vector<juce::uint8> mask; std::vector<History::Slice> points;
    std::vector<std::vector<juce::uint32>> shades; float shadeRoof = 0;
    void setOrder (bool clipFirst);
    float value (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }

    MakeLouderProcessor& proc;
    History& history;
    Layout& shown;
    juce::Component shaft;           // the big slider moves in here, so it goes out of sight behind the name
    Fader amount, feel, ceiling;
    InfoMark info;
    Part hot = none, grabbed = none;
    int grabbedAt = 0;
    bool moved = false;              // far enough to be a drag and not a click
    float widthsThen[3] = {}, stretchThen = 1;
    float reading = 0;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> sliders;
    juce::AudioProcessorValueTreeState::ButtonAttachment powerAttachment;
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

// The list that drops down from the preset box. It covers the page, so a click anywhere else closes it.
struct PresetMenu : juce::Component
{
    explicit PresetMenu (MakeLouderProcessor&);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override { point (rowAt (e.getPosition())); }
    void mouseDrag (const juce::MouseEvent& e) override { mouseMove (e); }
    void mouseExit (const juce::MouseEvent&) override { point (-1); }
    void mouseUp (const juce::MouseEvent&) override;
    void point (int row) { if (hot != row) { hot = row; repaint(); } }

private:
    static constexpr int rowHeight = 33;
    static juce::Rectangle<int> list() { return { 525, 64, 320, 12 + rowHeight * presetCount }; }
    static int rowAt (juce::Point<int>);
    MakeLouderProcessor& proc;
    int hot = -1;
};

// Shows the preset. A click opens the list, the arrows on its ends step through it.
struct PresetBox : juce::Component
{
    PresetBox (MakeLouderProcessor&, PresetMenu&);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override { point (sideAt (e.x)); }
    void mouseExit (const juce::MouseEvent&) override { point (none); }
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();

private:
    enum Side { none = -2, back = -1, middle = 0, next = 1 };
    Side sideAt (int x) const { return x < 38 ? back : x >= getWidth() - 38 ? next : middle; }
    void point (Side s) { if (hot != s) { hot = s; repaint(); } }
    MakeLouderProcessor& proc;
    PresetMenu& menu;
    Side hot = none;
    int shown = -2;
    bool changed = false;
};

struct MeterView : juce::Component
{
    explicit MeterView (MakeLouderProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { proc.restartLoudness(); }
    MakeLouderProcessor& proc;
    void refresh();
    float added = 0;                 // by the three panels together
private:
    juce::String seen[4]; int seenBar = -1, seenMark = -1;
};

class MakeLouderEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int designWidth = 1370, designHeight = 800;

    explicit MakeLouderEditor (MakeLouderProcessor&);
    ~MakeLouderEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void showInfo() { inflate.showInfo(); clip.showInfo(); limit.showInfo(); }
    ListenButton listen;
    PresetMenu presetMenu;
    PresetBox presetBox;
    OversamplingBox oversampling;
    void step (double seconds);         // brings everything up to date. Public for tests.

private:
    struct Backdrop : juce::Component { void paint (juce::Graphics&) override; };       // drawn once, then kept as a picture
    void timerCallback() override;
    void placeHeads();

    MakeLouderProcessor& proc;
    History history;
    Layout shown;
    juce::SharedResourcePointer<FlatLook> look;
    juce::Component page;
    Backdrop backdrop;
    GainView input, output;
    StageView inflate, clip, limit;
    MeterView meter;
    juce::AudioProcessorValueTreeState::ButtonAttachment listenAttachment;
    double lastTime = 0, sinceReading = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MakeLouderEditor)
};
