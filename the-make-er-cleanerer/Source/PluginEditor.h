#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "Quick.h"

using Rect = juce::Rectangle<float>;
using Point = juce::Point<float>;

namespace Look
{
    // Deep navy, teal glass, mint light. Names in the light blue of the ceiling tags.
    const juce::Colour window { 0xff031524 }, well { 0xff011a22 }, line { 0xff2f7488 }, grid { 0xff0b3239 },
        quiet { 0xffcfe6ee }, words { 0xfff4fcfe }, bright { 0xfff2ffff }, off { 0xff64899a }, ink { 0xff02161c },
        name { 0xffbdf4f1 }, change { 0xff62ffe9 }, edge { 0xff8fdde6 }, mint { 0xff36e2c8 };
    // Green, blue, purple, coral, yellow, pink. A band keeps its color.
    const juce::Colour bands[] { juce::Colour (0xff7ff29a), juce::Colour (0xff5fb6ff), juce::Colour (0xffb79bff), juce::Colour (0xffff8f9e), juce::Colour (0xffffd074), juce::Colour (0xffff9be0) };
    juce::Font font (float height);
}

// Where everything on the graph is.
namespace Graph
{
    inline constexpr float width = 1112, height = 668, scaleWidth = 38, wordsHeight = 28;
    inline float x (float hz) { return 44 + (width - 52) * std::log (hz / 16) / std::log (22000.0f / 16); }
    inline float hz (float x) { return 16 * std::pow (22000.0f / 16, (x - 44) / (width - 52)); }

    // What the zoom button steps through: the highest and lowest number, and how far apart the lines are, in dB.
    // The first one is only for bands that go off the usual one.
    struct View { int top, bottom, by; };
    inline constexpr View views[] = { { 32, -40, 8 }, { 16, -20, 4 }, { 8, -12, 4 } };
    inline constexpr int usual = 1, closest = (int) std::size (views) - 1;

    // Where 0 dB is and how tall one dB is.
    struct Scale
    {
        float zero, perDb;
        float y (float db) const { return zero - db * perDb; }
        bool operator!= (const Scale& o) const { return zero != o.zero || perDb != o.perDb; }
    };
    inline Scale scale (int zoom) { const float each = (height - 56) / (float) (views[zoom].top - views[zoom].bottom); return { 18 + (float) views[zoom].top * each, each }; }
}

struct FlatLook : juce::LookAndFeel_V4
{
    juce::Slider::SliderLayout getSliderLayout (juce::Slider&) override;
    void drawCornerResizer (juce::Graphics&, int w, int h, bool over, bool dragging) override;
};

// Anything that can explain itself in a line under the graph while the mouse is on it.
struct Explained { virtual ~Explained() = default; juce::String about; };

// A slider that goes up and down, drawn like a mixer fader, or a thin line from left to right.
struct Fader : juce::Slider, Explained
{
    enum Kind { big, small, across };
    Fader (Kind, const juce::String& name, const juce::String& about);
    ~Fader() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics&) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (onReset) onReset(); else Slider::mouseDoubleClick (e); }
    std::function<void()> onReset;
    juce::SharedResourcePointer<FlatLook> look;
    const Kind kind;
    bool lit = true;
};

// The little buttons: a band's power and solo, AUTO, the close cross, the two under the graph and the zoom on it.
struct SmallButton : juce::Button, Explained
{
    enum Kind { power, solo, automatic, cross, again, headphones, zoom };
    SmallButton (Kind, const juce::String& name, const juce::String& about);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    const Kind kind;
    juce::Colour colour = Look::mint;
    float progress = 1;             // for `again`: how far it has listened
};

// Two or three words in a row, one of them picked.
struct Choice : juce::Component, Explained
{
    Choice (juce::StringArray words, const juce::String& about);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { if (onPick) onPick (juce::jlimit (0, words.size() - 1, e.x * words.size() / getWidth())); }
    void show (int which, juce::Colour c) { if (picked != which || colour != c) { picked = which; colour = c; repaint(); } }
    std::function<void (int)> onPick;
    const juce::StringArray words;
    int picked = 0;
    juce::Colour colour;
};

struct GainView : juce::Component
{
    GainView (CleanerProcessor&, const char* id, const juce::String& name, const juce::String& under, const juce::String& about);
    void paint (juce::Graphics&) override;
    const juce::String name, under;
    juce::RangedAudioParameter& param;
    Fader gain;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    juce::String shown;
};

// What moves on the graph, smoothed a little so it is calm to look at.
struct Moving
{
    void step (CleanerProcessor&, double seconds, bool dragging);
    int zoom = Graph::usual, fits = Graph::usual; Graph::Scale scale = Graph::scale (Graph::usual);      // fits: the closest view that shows every band
    BandSettings bands[bandCount];
    float level[bandCount], change[bandCount] = {}, bell[bandCount] = {};
    std::array<float, Spectral::points> cut {};
    int beats = -1; double still = 1;

    // The song's spectrum, at even steps from left to right.
    static constexpr int columns = 278, order = 12, size = 1 << order;
    std::array<float, columns> song;
    Moving() { song.fill (-200); std::fill (level, level + bandCount, -90.0f); }
private:
    void listen();
    juce::dsp::FFT fft { order };
    std::vector<float> ring = std::vector<float> ((size_t) size, 0.0f), work = std::vector<float> ((size_t) size * 2, 0.0f);
    int at = 0; double sinceLook = 0;
};

class CleanerEditor;

// The graph with the bands on it. Drag a dot to move a band, drag a box around several to move them up and down together.
struct GraphView : juce::Component, Explained
{
    GraphView (CleanerProcessor&, Moving&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { point (dotAt (e.position)); }
    void mouseExit (const juce::MouseEvent&) override { point ({}); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    struct Dot { int band = -1; bool ring = false; bool operator== (const Dot& o) const { return band == o.band && ring == o.ring; } };
    Point place (Dot) const;                    // the dot shows how far a band can go; the ring, where its gain is
    Dot dotAt (Point) const;
    int add (Point);
    void select (juce::uint32 which);           // one bit for each band
    int only() const;                           // the selected band when there is just one, or -1
    int count() const { return juce::countNumberOfBits (selected); }
    bool has (int band) const { return (selected >> band & 1) != 0; }
    bool dragging() const { return grabbed.band >= 0; }

    std::function<void()> onSelect;
    std::function<void (int band, Point)> onMenu;
    juce::uint32 selected = 0;
    std::function<void (juce::Graphics&)> drawBack, drawFront;       // what is behind and in front of it

private:
    void point (Dot);
    void paintAreas (juce::Graphics&) const;
    void paintDots (juce::Graphics&) const;
    Quick quick; Quick::Pixels areas; Quick::Edge song; std::vector<juce::uint8> mask; juce::String bandsThen, dotsThen;
    CleanerProcessor& proc;
    Moving& moving;
    Dot hot, grabbed;
    float offset = 0, lastY = 0;                // from the mouse to the middle of the dot, and where the mouse was
    float ranges[bandCount] = {}, started = 0, by = 0;       // in dB: where they were, and how far the drag has come
    bool moved = false, boxing = false, wasSelected = false;
    Rect box;
    juce::uint32 before = 0;
};

// Everything about one band. Opens under the graph when a band is clicked.
struct PanelView : juce::Component
{
    explicit PanelView (CleanerProcessor&, Moving&);
    void paint (juce::Graphics&) override;
    void show (int band);
    void refresh();

    int band = -1;
    SmallButton power, solo, close, autoThreshold, autoAttack, autoRelease;
    Choice mode, channel, follows;
    Fader gain, range, threshold, width, sharp, attack, release;

private:
    struct Knob { Fader* fader; const char *id, *automatic; juce::String text; };
    std::vector<Knob> knobs;
    juce::RangedAudioParameter& param (const char* id) const { return proc.param (band, id); }
    CleanerProcessor& proc;
    Moving& moving;
    BandSettings now;
};

// A list that covers the page, so a click beside it closes it.
struct ListView : juce::Component
{
    struct Row { juce::String text, side; bool ticked = false; int id = 0; };       // no text: a line
    void open (std::vector<Row>, Rect place, float rowHeight, juce::Colour);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override { const int r = rowAt (e.position); if (r != hot) { hot = r; repaint(); } }
    void mouseDrag (const juce::MouseEvent& e) override { mouseMove (e); }
    void mouseUp (const juce::MouseEvent&) override;
    static float heightOf (const std::vector<Row>&, float rowHeight);
    Rect rowPlace (int) const;
    std::function<void (int id)> onPick;
    std::vector<Row> rows;
private:
    int rowAt (Point) const;
    Rect place; float rowHeight = 33; int hot = -1; juce::Colour colour;
};

struct PresetBox : juce::Component, Explained
{
    explicit PresetBox (CleanerProcessor&);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override { point (sideAt (e.x)); }
    void mouseExit (const juce::MouseEvent&) override { point (none); }
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();
    std::function<void()> onOpen;
    std::function<void()> onPick;
private:
    enum Side { none = -2, back = -1, middle = 0, next = 1 };
    Side sideAt (int x) const { return x < 40 ? back : x >= getWidth() - 40 ? next : middle; }
    void point (Side s) { if (hot != s) { hot = s; repaint(); } }
    CleanerProcessor& proc;
    Side hot = none; int shown = -5; bool changed = false;
};

class CleanerEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int designWidth = 1288, designHeight = 800;

    explicit CleanerEditor (CleanerProcessor&);
    ~CleanerEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void tell (bool on) { told = on; }  // keeps the explanation open. Public for tests.
    void step (double seconds);         // brings everything up to date. Public for tests.
    juce::Component page;

private:
    struct Backdrop : juce::Component { void paint (juce::Graphics&) override; };       // drawn once, then kept as pictures
    struct Scaled : juce::Component
    {
        int zoom = Graph::usual; Graph::Scale scale = Graph::scale (Graph::usual);
        template <class Draw> void lines (Draw draw) const      // the lines across, from top to bottom
        { const int by = Graph::views[zoom].by; for (int d = 64; d >= -80; d -= by) if (const float at = scale.y ((float) d); at > 8 && at < Graph::height - Graph::wordsHeight) draw (d, at); }
    };
    struct GraphBack : Scaled { void paint (juce::Graphics&) override; };
    struct GraphFront : Scaled { void paint (juce::Graphics&) override; };
    struct Hint : juce::Component { void paint (juce::Graphics&) override; juce::String text; };
    void timerCallback() override;
    void openPresets();
    void openBand (int band, Point);

    CleanerProcessor& proc;
    juce::SharedResourcePointer<FlatLook> look;
    Moving moving;
    Backdrop backdrop;
    GraphBack back;
    GraphFront front;
    Hint hint;

public:
    GraphView graph;
    PanelView panel;
    GainView input, mix, output;
    SmallButton listens, again, difference, zoom;
    PresetBox presetBox;
    ListView list;

private:
    juce::AudioProcessorValueTreeState::ButtonAttachment differenceAttachment;
    double lastTime = 0;
    void placePanel();
    struct Bubble : juce::Component { void paint (juce::Graphics&) override; } bubble;      // says what listening does, while the mouse is on it
    double rested = 0; bool told = false;
    int seenZoom = Graph::usual; bool unplaced = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CleanerEditor)
};
