#include "Checker.h"
#include "BinaryData.h"
#include "Logo.h"

using Align = juce::Justification; using Rect = juce::Rectangle<float>; using Text = juce::String;

//==============================================================================
// The mastering chain's look: deep navy, teal glass, mint light.
namespace Look
{
const juce::Colour well { 0xff011a22 }, line { 0xff2f7488 }, quiet { 0xffcfe6ee }, words { 0xfff4fcfe }, bright { 0xfff2ffff }, off { 0xff7fa3b3 }, ink { 0xff02161c },
    name { 0xffbdf4f1 }, edge { 0xff8fdde6 }, mint { 0xff36e2c8 }, light { 0xff7ff29a }, medium { 0xffffd93d }, heavy { 0xffff9a3d }, avoid { 0xffff5a5f };
juce::Colour rgb (juce::uint32 c) { return juce::Colour (0xff000000 | c); }
juce::Font font (float h) { static const auto face = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratSemiBold_ttf, BinaryData::MontserratSemiBold_ttfSize); return juce::Font (juce::FontOptions (face).withPointHeight (h)); }
void write (juce::Graphics& g, Rect r, float size, const Text& t, juce::Colour c, Align a = Align::centredLeft) { g.setColour (c); g.setFont (font (size)); g.drawText (t, r, a, true); }
juce::ColourGradient fade (Rect r, juce::Colour a, juce::Colour b, juce::Colour c) { juce::ColourGradient g (a, 0, r.getY(), c, 0, r.getBottom(), false); g.addColour (0.5, b); return g; }
void card (juce::Graphics& g, Rect r) { g.setGradientFill (fade (r, rgb (0x032d38), rgb (0x011e27), rgb (0x001c23))); g.fillRoundedRectangle (r, 13); g.setGradientFill (fade (r, rgb (0x4fbfc0).withAlpha (0.38f), rgb (0x4fbfc0).withAlpha (0.6f), rgb (0x5ff0de))); g.drawRoundedRectangle (r.reduced (0.7f), 13, 1.4f); }
Text percent (double v) { return Text (v, v < 9.995 ? 2 : 1) + "%"; }
}

struct Bar : juce::LookAndFeel_V4      // scroll bars and typing in the same colors
{
    Bar()
    {
        setColour (juce::TextEditor::backgroundColourId, Look::rgb (0x052234)); setColour (juce::TextEditor::outlineColourId, Look::line); setColour (juce::TextEditor::focusedOutlineColourId, Look::edge);
        setColour (juce::TextEditor::textColourId, Look::words); setColour (juce::CaretComponent::caretColourId, Look::mint); setColour (juce::TextEditor::highlightColourId, Look::mint.withAlpha (0.35f));
        setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    }
    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool, int at, int size, bool over, bool down) override
    { juce::ignoreUnused (x, h, y); g.setColour (Look::line.withAlpha (over || down ? 1.0f : 0.6f)); g.fillRoundedRectangle (Rect ((float) w - 6, (float) at, 4, (float) size), 2); }
    void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& t) override { g.setColour (t.hasKeyboardFocus (true) ? Look::edge : Look::line); g.drawRoundedRectangle (Rect (0, 0, (float) w, (float) h).reduced (0.5f), 8, 1); }
    void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&) override { g.setColour (Look::rgb (0x052234)); g.fillRoundedRectangle (Rect (0, 0, (float) w, (float) h), 8); }
};

// Anything that explains itself in the line at the bottom while the pointer is on it.
struct Explained { Text about; virtual ~Explained() = default; };

struct Button : juce::Button, Explained
{
    enum Kind { plain, main, cross } kind;
    Button (const Text& t, Kind k, const Text& tells) : juce::Button (t), kind (k) { about = tells; setButtonText (t); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f); const float dim = isEnabled() ? 1.0f : 0.4f;
        if (kind == cross) { juce::Path p; const auto c = r.withSizeKeepingCentre (9, 9); p.startNewSubPath (c.getTopLeft()); p.lineTo (c.getBottomRight()); p.startNewSubPath (c.getTopRight()); p.lineTo (c.getBottomLeft()); g.setColour ((over ? Look::bright : Look::off).withMultipliedAlpha (dim)); g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); return; }
        const bool lit = kind == main || getToggleState();
        g.setColour ((lit ? Look::mint.brighter (over ? 0.2f : 0.0f).darker (down ? 0.15f : 0.0f) : Look::rgb (over ? 0x0a3448 : 0x052234)).withMultipliedAlpha (dim)); g.fillRoundedRectangle (r, 8);
        if (! lit) { g.setColour ((over ? Look::edge : Look::line).withMultipliedAlpha (dim)); g.drawRoundedRectangle (r, 8, 1); }
        Look::write (g, r, kind == main ? 13.5f : 10.5f, getButtonText(), (lit ? Look::ink : over ? Look::words : Look::quiet).withMultipliedAlpha (dim), Align::centred);
    }
};

struct Choice : juce::Component, Explained
{
    Choice (juce::StringArray w, int first, const Text& tells) : options (std::move (w)), picked (first) { about = tells; setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f); const float dim = isEnabled() ? 1.0f : 0.45f; g.setColour (Look::rgb (0x052234)); g.fillRoundedRectangle (r, 8); g.setColour (Look::line.withMultipliedAlpha (dim)); g.drawRoundedRectangle (r, 8, 1);
        for (int i = 0; i < options.size(); ++i)
        {
            const Rect cell (r.getX() + r.getWidth() * (float) i / (float) options.size(), r.getY(), r.getWidth() / (float) options.size(), r.getHeight());
            if (i == picked) { g.setColour (Look::mint.withMultipliedAlpha (dim)); g.fillRoundedRectangle (cell.reduced (2.5f), 6); }
            Look::write (g, cell, 10.5f, options[i], (i == picked ? Look::ink : Look::quiet).withMultipliedAlpha (dim), Align::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { const int i = juce::jlimit (0, options.size() - 1, e.x * options.size() / juce::jmax (1, getWidth())); if (i != picked) { picked = i; repaint(); if (changed) changed(); } }
    juce::StringArray options; int picked; std::function<void()> changed;
};

// The little box beside the pointer that says what something means.
struct Bubble : juce::Component
{
    Bubble() { setInterceptsMouseClicks (false, false); setVisible (false); }
    void show (juce::Point<float> at, int right, int bottom)
    {
        words = {}; words.append (text, Look::font (11.5f), Look::words); words.setLineSpacing (2.5f); juce::TextLayout l; l.createLayout (words, 270);
        const int w = (int) std::ceil (l.getWidth()) + 28, h = (int) std::ceil (l.getHeight()) + 24; int x = (int) at.x - w / 2, y = (int) at.y + 24; if (y + h > bottom - 6) y = (int) at.y - h - 14;
        setBounds (juce::jlimit (6, right - w - 6, x), y, w, h); toFront (false); setVisible (true);
    }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1); g.setColour (Look::rgb (0x0a3a4c)); g.fillRoundedRectangle (r, 9); g.setColour (Look::mint); g.drawRoundedRectangle (r, 9, 1.4f);
        words.draw (g, r.reduced (13, 11));
    }
    Text text; juce::AttributedString words;
};

//==============================================================================
// The rating out of 10. The steps are fixed, so a score means the same every time, whatever else is on the list.
// Simple EQs and compressors measured 0.05 to 0.5% of a core, most reverbs 0.2 to 3%, a modeled tube amp 7%. The line is where
// about six of a plug-in fill a whole core, and a DAW runs everything on one track on the same core.
namespace Rating
{
constexpr double upTo[] = { 0.5, 1, 2, 3.5, 5, 8, 11, 15, 25 }; constexpr int line = 8;      // from 9 on it's better avoided
int of (double percent) { int n = 1; for (double u : upTo) if (percent >= u) ++n; return n; }
juce::Colour colour (int n) { return n <= 3 ? Look::light : n <= 6 ? Look::medium : n <= line ? Look::heavy : Look::avoid; }
Text word (int n) { return n <= 3 ? "Light" : n <= 6 ? "Medium" : n <= line ? "Heavy" : "Very heavy"; }
// Ten blocks, lit up to n, with the line in front of the red ones.
void draw (juce::Graphics& g, Rect r, int n)
{
    const float gap = 3, step = (r.getWidth() + gap) / 10;
    for (int i = 1; i <= 10; ++i) { g.setColour (colour (i).withAlpha (i <= n ? 1.0f : 0.14f)); g.fillRoundedRectangle (r.getX() + step * (float) (i - 1), r.getY(), step - gap, r.getHeight(), 2.5f); }
    g.setColour (Look::bright); g.fillRect (Rect (r.getX() + step * (float) line - gap / 2 - 0.75f, r.getY() - 4, 1.5f, r.getHeight() + 8));
}
}

//==============================================================================
struct Entry
{
    Installed plugin; Text state; int copy = 1;
    enum { waiting, testing, tested, failed } now = waiting; Result result; double before = -1;       // before: the last test with the same settings
    enum { none, queued, searching, found, lost } top = none; Result peak;       // the same plug-in at the heaviest settings that could be found
    double heaviest() const { return juce::jmax (peak.sound, result.sound); }
    Text title() const { return (plugin.format == "VST3" && result.name.isNotEmpty() ? result.name : plugin.name) + (copy > 1 ? " (" + Text (copy) + ")" : ""); }
};

// Where the columns are, for the headings and the rows.
namespace Column { constexpr float bar = 214, barWidth = 140, rating = 358, sound = 434, worst = 506, drawing = 582, silent = 656, copies = 716, width = 62; }

struct Row : juce::Component
{
    Row (std::shared_ptr<Entry> e) : entry (std::move (e))
    {
        for (auto* b : { &knobs, &twin, &cut }) addAndMakeVisible (b);
    }
    void resized() override { knobs.setBounds (14, 37, 52, 19); twin.setBounds (70, 37, 64, 19); cut.setBounds (getWidth() - 25, 17, 24, 24); }
    void paint (juce::Graphics& g) override
    {
        const auto& e = *entry; const float h = (float) getHeight(), middle = 20; g.setColour (Look::rgb (0x0b3239)); g.fillRect (Rect (14, h - 1, (float) getWidth() - 28, 1));
        Look::write (g, { 14, 5, 194, 17 }, 12.5f, e.title(), Look::words);
        const auto maker = e.result.maker.isNotEmpty() ? e.result.maker : e.plugin.maker, version = e.result.version.isNotEmpty() ? e.result.version : e.plugin.version;
        Look::write (g, { 14, 21, 194, 14 }, 9, maker + (maker.isNotEmpty() && version.isNotEmpty() ? "  " : "") + version, Look::off);
        if (e.state.isNotEmpty()) Look::write (g, { 140, 38, 74, 17 }, 9, "your settings", Look::mint);
        const Rect track (Column::bar, middle + 4, Column::barWidth, 14);
        if (e.now == Entry::failed) { g.setColour (Look::avoid); g.setFont (Look::font (10.5f)); g.drawFittedText (e.result.error, juce::Rectangle<int> ((int) Column::bar, 6, getWidth() - (int) Column::bar - 40, 50), Align::centredLeft, 3); return; }
        if (e.now != Entry::tested) { g.setColour (Look::rgb (0x052a36)); g.fillRoundedRectangle (track, 4); }
        if (e.now == Entry::waiting) { Look::write (g, { Column::rating + 8, middle, 200, 22 }, 11, "Ready to test", Look::off); return; }
        if (e.now == Entry::testing) { sweep (g, track); Look::write (g, { Column::rating + 8, middle, 420, 22 }, 11, "Testing...", Look::mint); return; }
        const Text note = e.top != Entry::none ? Text (e.state.isNotEmpty() ? "with your settings" : "as it opens") : e.before >= 0 ? "last time " + Look::percent (e.before) : least > 0 && e.result.sound > least * 1.05 ? Text (e.result.sound / least, 1) + "x the lightest" : e.result.delay == 0 ? Text ("no delay") : "delay " + Text (e.result.delay) + " samples";
        numbers (g, e.result, middle, note);
        if (e.top == Entry::none) return;
        const float below = middle + lower; g.setColour (Look::rgb (0x0b3239)); g.fillRect (Rect (Column::bar, below - 9, (float) getWidth() - 14 - Column::bar, 1));
        if (e.top == Entry::found) return numbers (g, e.peak.sound >= e.result.sound ? e.peak : e.result, below, "at its heaviest");
        if (e.top == Entry::lost) { g.setColour (Look::avoid); g.setFont (Look::font (10.5f)); g.drawFittedText (e.peak.error, juce::Rectangle<int> ((int) Column::bar, (int) below - 6, getWidth() - (int) Column::bar - 40, 44), Align::centredLeft, 3); return; }
        const Rect lane = track.translated (0, lower); g.setColour (Look::rgb (0x052a36)); g.fillRoundedRectangle (lane, 4); if (e.top == Entry::searching) sweep (g, lane);
        Look::write (g, { Column::rating + 8, below, 420, 22 }, 11, e.top == Entry::searching ? "Trying lots of settings. This can take a minute or so." : "Next: finding its heaviest settings", e.top == Entry::searching ? Look::mint : Look::off);
    }
    static void sweep (juce::Graphics& g, Rect lane)
    {
        g.setColour (Look::mint.withAlpha (0.4f)); const auto p = (float) (juce::Time::getMillisecondCounter() % 1500) / 1500; g.saveState(); g.reduceClipRegion (lane.toNearestInt()); g.fillRoundedRectangle (lane.withWidth (50).translated (p * (lane.getWidth() + 50) - 50, 0), 4); g.restoreState();
    }
    // One line of results: the rating and everything to the right of it.
    static void numbers (juce::Graphics& g, const Result& r, float middle, const Text& note)
    {
        const Rect track (Column::bar, middle + 4, Column::barWidth, 14); const int score = Rating::of (r.sound); const auto c = Rating::colour (score); Rating::draw (g, track, score);
        juce::AttributedString big; big.append (Text (score), Look::font (21), c); big.append ("/10", Look::font (10), Look::off); big.setJustification (Align::centred); big.draw (g, { Column::rating, middle - 7, Column::width + 12, 26 });
        Look::write (g, { Column::rating - 6, middle + 20, Column::width + 24, 15 }, 10, Rating::word (score), c, Align::centred);
        const auto cell = [&] (float x, const Text& t, juce::Colour ink, float size) { Look::write (g, { x, middle, Column::width + 12, 22 }, size, t, ink, Align::centred); };
        cell (Column::sound, Look::percent (r.sound), Look::words, 11.5f); cell (Column::worst, Look::percent (r.worst), Look::quiet, 11.5f);
        cell (Column::drawing, r.drawing < 0 ? Text ("-") : "+" + Look::percent (r.drawing), Look::quiet, 11.5f); cell (Column::silent, r.silent < 0 ? Text ("-") : Look::percent (r.silent), Look::quiet, 11.5f);
        const int fit = (int) (0.8 * juce::SystemStats::getNumPhysicalCpus() * 100 / juce::jmax (0.01, r.sound, r.live)); cell (Column::copies, fit > 999 ? Text ("999+") : Text (fit), Look::quiet, 11.5f);
        Look::write (g, { Column::bar - 1, middle + 22, 152, 14 }, 9, note, Look::off);
    }
    static constexpr float lower = 50;       // how far down the heaviest settings go
    std::shared_ptr<Entry> entry; double least = 0;
    Button knobs { "Knobs", Button::plain, "Opens the plugin so you can set it how you'd really use it. Close its window and the test uses those settings." }, twin { "Duplicate", Button::plain, "Adds this plugin a second time, so you can compare two settings." }, cut { "Remove", Button::cross, "Takes this plugin off the list." };
};

//==============================================================================
struct Checker : juce::Component, juce::ListBoxModel, juce::Timer
{
    static constexpr int width = 1180, height = 720;
    struct Face : juce::Component { Checker& c; Face (Checker& o) : c (o) {} void paint (juce::Graphics& g) override { c.draw (g); } } face { *this };

    Checker (bool example = false) : practice (example)
    {
        setLookAndFeel (&look); addAndMakeVisible (face); face.setSize (width, height);
        for (juce::Component* c : { (juce::Component*) &search, (juce::Component*) &kind, (juce::Component*) &list, (juce::Component*) &rate, (juce::Component*) &block, (juce::Component*) &window, (juce::Component*) &rows, (juce::Component*) &go, (juce::Component*) &most, (juce::Component*) &copy, (juce::Component*) &again, (juce::Component*) &clear }) face.addAndMakeVisible (c);
        search.setBounds (36, 116, 268, 32); search.setFont (Look::font (12)); search.setIndents (11, 8); search.setTextToShowWhenEmpty ("Search plugins or makers", Look::off); search.onTextChange = [this] { filter(); };
        kind.setBounds (36, 156, 196, 28); kind.changed = [this] { filter(); }; again.setBounds (238, 156, 66, 28); again.onClick = [this] { look_up(); };
        list.setModel (this); list.setRowHeight (38); list.setBounds (26, 192, 288, 446); list.setOutlineThickness (0); list.getViewport()->setScrollBarThickness (10);
        rate.setBounds (550, 38, 180, 28); block.setBounds (750, 38, 240, 28); window.setBounds (1010, 38, 146, 28); window.setClickingTogglesState (true); window.setToggleState (true, juce::dontSendNotification);
        rate.changed = block.changed = [this] { settingsChanged(); }; window.onClick = [this] { settingsChanged(); };
        rows.setBounds (338, 134, 816, 432); rows.setViewedComponent (&column, false); rows.setScrollBarsShown (true, false); rows.setScrollBarThickness (10); column.setSize (806, 10);
        go.setBounds (330, 658, 112, 38); go.onClick = [this] { busy() ? stop() : start (false); };
        most.setBounds (450, 658, 130, 38); most.onClick = [this] { start (true); };
        copy.setBounds (588, 658, 98, 38); clear.setBounds (694, 658, 56, 38); clear.onClick = [this] { entries.clear(); rebuild(); save(); };
        copy.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (report()); say ("Copied. Paste it anywhere with Command + V."); };
        face.addChildComponent (bubble); setSize (width, height); addMouseListener (this, true); scratch = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Plugin CPU Checker " + Text (juce::Time::currentTimeMillis()));
        if (! practice) { scratch.createDirectory(); restore(); juce::MessageManager::callAsync ([safe = juce::Component::SafePointer (this)] { if (safe != nullptr) safe->look_up(); }); }
        rebuild(); startTimerHz (20);
    }
    ~Checker() override { child.kill(); scratch.deleteRecursively(); setLookAndFeel (nullptr); }
    void resized() override { face.setTransform (juce::AffineTransform::scale ((float) getWidth() / width, (float) getHeight() / height)); }

    //==============================================================================
    void draw (juce::Graphics& g)
    {
        const Rect all (0, 0, width, height); juce::ColourGradient deep (Look::rgb (0x07263c), 0, 0, Look::rgb (0x043042), 0, all.getBottom(), false);
        deep.addColour (0.06, Look::rgb (0x041a2d)); deep.addColour (0.3, Look::rgb (0x031625)); deep.addColour (0.8, Look::rgb (0x031424)); deep.addColour (0.93, Look::rgb (0x031d30)); g.setGradientFill (deep); g.fillAll();
        Look::write (g, { 28, 26, 320, 30 }, 23, "Plugin CPU Checker", Look::name); Look::write (g, { 28, 55, 320, 16 }, 10, "Measured on this computer. Lower is lighter.", Look::off);
        Look::write (g, { 552, 20, 180, 14 }, 10, "Sample rate", Look::quiet); Look::write (g, { 752, 20, 240, 14 }, 10, "Buffer size", Look::quiet); Look::write (g, { 1012, 20, 144, 14 }, 10, "Also test with", Look::quiet);
        Look::card (g, { 24, 88, 292, 556 }); Look::card (g, { 330, 88, 826, 556 });
        Look::write (g, { 38, 94, 200, 20 }, 11, "Pick plugins", Look::name);
        const auto head = [&] (float x, float w, const Text& t, Align a) { Look::write (g, { 338 + x, 98, w, 26 }, 10, t, Look::name, a); };
        head (14, 190, "Plugin", Align::centredLeft); head (Column::rating, 74, "Rating", Align::centred); head (Column::sound, 74, "CPU", Align::centred); head (Column::worst - 4, 82, "Worst spike", Align::centred); head (Column::drawing - 4, 82, "Window open", Align::centred); head (Column::silent - 4, 82, "No sound", Align::centred); head (Column::copies - 4, 82, "Would fit", Align::centred);
        g.setColour (Look::line.withAlpha (0.6f)); g.fillRect (Rect (345, 129, 797, 1));
        // What the rating and the percentage mean, always in view.
        g.fillRect (Rect (345, 570, 797, 1)); Rating::draw (g, { 352, 586, 300, 14 }, 10);
        const auto under = [&] (int from, int to, juce::Colour c) { Look::write (g, { 352 + 30.3f * (float) (from - 1) - 8, 607, 30.3f * (float) (to - from + 1) + 13, 14 }, 9.5f, Rating::word (from), c, Align::centred); }; under (1, 3, Look::light); under (4, 6, Look::medium); under (7, 8, Look::heavy); under (9, 10, Look::avoid);
        g.setColour (Look::quiet); g.setFont (Look::font (10)); g.drawFittedText ("Try to stay left of the line. Past it, a few on one track can make your music crackle.\nCPU % is how busy the plugin keeps one of your computer's " + Text (juce::SystemStats::getNumPhysicalCpus()) + " cores. At 10%, about ten of them would fill that core.", { 690, 576, 452, 60 }, Align::centredLeft, 4, 1.0f);
        if (entries.empty()) { Look::write (g, { 338, 300, 816, 26 }, 16, "Click plugins on the left, then press Test", Look::quiet, Align::centred); Look::write (g, { 338, 328, 816, 18 }, 11, "Test takes about 15 seconds each. Find the max also looks for its heaviest settings, usually under a minute each.", Look::off, Align::centred); }
        if (! practice && found.empty()) Look::write (g, { 24, 380, 292, 20 }, 11, looked ? "No plugins found" : "Looking for plugins...", Look::off, Align::centred);
        g.setColour (Look::quiet); g.setFont (Look::font (10)); g.drawFittedText (line, { 764, 652, 270, 50 }, Align::centredLeft, 4, 1.0f);
        auto mark = juce::Drawable::parseSVGPath (Logo::outline); mark.setUsingNonZeroWinding (false); g.setColour (Look::rgb (0x569eac)); g.fillPath (mark, mark.getTransformToScaleToFit (1045, 668, 111, 20, true, Align::centredRight));
        g.setColour (Look::off); g.setFont (Look::font (10)); g.drawText (Text (entries.size()) + (entries.size() == 1 ? " plugin picked" : " plugins picked"), Rect (38, 660, 270, 30), Align::centredLeft, false);
    }

    // What the thing under the pointer means. It shows up right beside the pointer after a moment.
    Text meaning (const juce::MouseEvent& e)
    {
        for (auto* c = e.eventComponent; c != nullptr; c = c->getParentComponent()) if (auto* x = dynamic_cast<Explained*> (c)) return x->about;
        if (auto* r = dynamic_cast<Row*> (e.eventComponent)) if (r->entry->top == Entry::found && e.y > 62 && e.x < Column::rating)
            return r->entry->peak.sound <= r->entry->result.sound ? Text ("Nothing it tried was heavier than how it was already set.") : r->entry->peak.how.isEmpty() ? Text ("The heaviest it found.") : "Heaviest with " + shortly (r->entry->peak.how);
        const auto p = e.getEventRelativeTo (&face).position.translated (-338, 0); if (p.y < 98 || p.y > 566 || p.x < Column::bar || p.x > Column::copies + 80 || (p.y > 128 && entries.empty())) return {};
        return p.x < Column::sound ? "How heavy the plugin is, from 1 (lightest) to 10 (heaviest). Try to stay left of the white line, which is 8 or lower."
             : p.x < Column::worst ? "How much of one core the plugin uses while music plays and its window is closed. 100% would be one whole core."
             : p.x < Column::drawing ? "The plugin's hardest single moment. If this is a lot higher than its CPU, it can make your music crackle even when its CPU looks low."
             : p.x < Column::silent ? "The extra CPU the plugin uses while you have its window open, mostly for drawing its picture. It goes away when you close the window."
             : p.x < Column::copies ? "What the plugin still uses when no music is playing. Lower is better, because it adds up in a big song."
             : "About how many copies of this plugin your computer could run at once, if nothing else was running. It's a rough guess.";
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto t = meaning (e); pointer = e.getEventRelativeTo (&face).position; if (t == bubble.text) return;
        bubble.text = t; bubble.setVisible (false); rested = juce::Time::getMillisecondCounterHiRes();
    }
    void mouseEnter (const juce::MouseEvent& e) override { mouseMove (e); }
    void mouseExit (const juce::MouseEvent&) override { bubble.text = {}; bubble.setVisible (false); }
    void mouseDown (const juce::MouseEvent&) override { bubble.setVisible (false); rested = 1e18; }       // out of the way once it's clicked
    static Text shortly (const Text& how) { auto all = juce::StringArray::fromTokens (how, ",", ""); if (all.size() <= 5) return how; all.removeRange (5, all.size()); return all.joinIntoString (",") + ". Copy results has the rest."; }
    Text usual() const
    {
        if (busy()) return settingUp ? "Set the plugin how you like it, then close its window." : current->top == Entry::searching ? "Turning the knobs by itself to find the heaviest settings. Leave the computer alone until it's done." : window.getToggleState() ? "Plugin windows open and close by themselves, to measure what the open window uses. Don't touch them, or the numbers change." : "Testing. For the best result, leave the computer alone until it's done.";
        return "Loads plugins the way Logic and Ableton do. Their own meters count differently, so compare plugins here, not the exact numbers.";
    }
    void say (const Text& t) { if (t != line) { line = t; face.repaint (756, 645, 285, 65); } }

    //============================================================================== the list on the left
    void look_up() { found = findInstalled(); looked = true; const bool some = std::any_of (found.begin(), found.end(), [] (auto& p) { return p.format == "AudioUnit"; }); if (! some && ! found.empty()) { kind.picked = 1; kind.repaint(); } filter(); face.repaint(); }
    void filter()
    {
        shown.clear(); for (auto& p : found) if (p.format == (kind.picked == 0 ? "AudioUnit" : "VST3") && (search.isEmpty() || (p.maker + " " + p.name).containsIgnoreCase (search.getText().trim()))) shown.push_back (p);
        list.updateContent(); list.repaint();
    }
    int getNumRows() override { return (int) shown.size(); }
    bool picked (const Installed& p) const { return std::any_of (entries.begin(), entries.end(), [&] (auto& e) { return e->plugin == p; }); }
    void paintListBoxItem (int i, juce::Graphics& g, int w, int h, bool) override
    {
        if (i >= (int) shown.size()) return;
        const auto& p = shown[(size_t) i]; const bool on = picked (p); const Rect r (6, 1, (float) w - 18, (float) h - 2);
        if (on) { g.setColour (Look::mint.withAlpha (0.16f)); g.fillRoundedRectangle (r, 7); g.setColour (Look::mint); g.fillEllipse (r.getRight() - 18, r.getCentreY() - 4, 8, 8); }
        Look::write (g, { 16, 4, r.getWidth() - 36, 17 }, 11.5f, p.name, on ? Look::bright : Look::quiet); Look::write (g, { 16, 19, r.getWidth() - 36, 14 }, 8.5f, (p.maker.isEmpty() ? p.format : p.maker) + (p.version.isEmpty() ? "" : "  " + p.version), Look::off);
    }
    void listBoxItemClicked (int i, const juce::MouseEvent&) override
    {
        if (busy() || i >= (int) shown.size()) return; const auto p = shown[(size_t) i];
        if (picked (p)) entries.erase (std::remove_if (entries.begin(), entries.end(), [&] (auto& e) { return e->plugin == p; }), entries.end()); else add (p);
        rebuild(); save();
    }
    void add (const Installed& p, const Text& state = {}, int copyNumber = 1) { auto e = std::make_shared<Entry>(); e->plugin = p; e->state = state; e->copy = copyNumber; entries.push_back (e); }

    //============================================================================== the results
    void rebuild()
    {
        views.clear(); double least = 0; for (auto& e : entries) if (e->now == Entry::tested) { least = least <= 0 ? e->result.sound : juce::jmin (least, e->result.sound); }
        int y = 0;
        for (auto& e : entries)
        {
            auto* r = views.add (new Row (e)); r->least = least; column.addAndMakeVisible (r); const int tall = e->now == Entry::tested && e->top != Entry::none ? 62 + (int) Row::lower : 62; r->setBounds (0, y, column.getWidth(), tall); y += tall;
            for (auto* b : { &r->knobs, &r->twin, &r->cut }) b->setEnabled (! busy());
            // Later, because all of these remake the rows, and with them the button that was clicked.
            const auto later = [this] (std::function<void()> f) { return [safe = juce::Component::SafePointer (this), f] { juce::MessageManager::callAsync ([safe, f] { if (safe != nullptr && ! safe->busy()) f(); }); }; };
            r->cut.onClick = later ([this, e] { entries.erase (std::remove (entries.begin(), entries.end(), e), entries.end()); rebuild(); save(); });
            r->twin.onClick = later ([this, e] { int n = 1; for (auto& o : entries) if (o->plugin == e->plugin) n = juce::jmax (n, o->copy + 1); add (e->plugin, e->state, n); rebuild(); save(); });
            r->knobs.onClick = later ([this, e] { settingUp = true; current = e; launch ("--adjust"); });
        }
        column.setSize (column.getWidth(), y); const bool idle = ! busy();
        go.setButtonText (idle ? "Test" : "Stop"); go.setEnabled (! entries.empty()); most.setEnabled (idle && ! entries.empty()); clear.setEnabled (idle && ! entries.empty()); rate.setEnabled (idle); block.setEnabled (idle); window.setEnabled (idle); list.setEnabled (idle); again.setEnabled (idle);
        copy.setEnabled (std::any_of (entries.begin(), entries.end(), [] (auto& e) { return e->now == Entry::tested; })); say (usual()); repaint();
    }
    void settingsChanged() { for (auto& e : entries) { e->now = Entry::waiting; e->top = Entry::none; } rebuild(); save(); }
    Setup setup() const { return { rate.options[rate.picked].getDoubleValue() * 1000, block.options[block.picked].getIntValue(), window.getToggleState() }; }

    //============================================================================== testing, one plug-in at a time
    bool busy() const { return current != nullptr; }
    void start (bool top)       // looking for the heaviest settings keeps the results there are
    {
        for (auto& e : entries) { if (! top || e->now != Entry::tested) e->now = Entry::waiting; e->top = top ? Entry::queued : Entry::none; } next();
    }
    void stop() { child.kill(); current = nullptr; settingUp = false; for (auto& e : entries) { if (e->now == Entry::testing) e->now = Entry::waiting; if (e->top == Entry::queued || e->top == Entry::searching) e->top = Entry::none; } rebuild(); }
    void next()
    {
        current = nullptr; settingUp = false;
        for (auto& e : entries) if (e->now == Entry::waiting) { current = e; e->now = Entry::testing; e->result = {}; launch ("--measure"); return; }
        for (auto& e : entries) if (e->top == Entry::queued) { if (e->now != Entry::tested) { e->top = Entry::none; continue; } current = e; e->top = Entry::searching; e->peak = {}; launch ("--measure"); return; }
        const auto last = [] (const Entry& e) { return e.now == Entry::tested ? e.result.sound : 1e9; };
        std::stable_sort (entries.begin(), entries.end(), [&] (auto& a, auto& b) { return last (*a) < last (*b); }); rebuild(); save();
    }
    // What was found before for this plug-in with these settings.
    juce::Identifier nameFor (const Entry& e, const char* kindOf) const { return Text (kindOf) + Text::toHexString ((e.plugin.id + "|" + Text (rate.picked) + "|" + Text (block.picked) + "|" + e.state).hashCode64()); }
    juce::var remembered (const Entry& e) const { return history[nameFor (e, "m")]; }
    void launch (const Text& what)
    {
        Job job { current->plugin, setup(), current->state }; if (current->top == Entry::searching) { job.find = true; job.setup.window = false; const auto k = remembered (*current); job.known = k["mix"].toString(); job.knownFor = k["version"].toString(); } const auto in = scratch.getChildFile ("job.json"); out = scratch.getChildFile ("result.json"); out.deleteFile(); in.replaceWithText (juce::JSON::toString (job.toVar()));
        if (! child.start (juce::StringArray { juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName(), what, in.getFullPathName(), out.getFullPathName() }, 0)) { stop(); return; }
        began = juce::Time::getMillisecondCounterHiRes(); rebuild();
    }
    void timerCallback() override
    {
        if (bubble.text.isNotEmpty() && ! bubble.isVisible() && juce::Time::getMillisecondCounterHiRes() - rested > 350) bubble.show (pointer, width, height);
        if (! busy() || practice) return;
        for (auto* v : views) if (v->entry == current) v->repaint ((int) Column::bar, 0, (int) Column::barWidth, v->getHeight());
        const bool searching = current->top == Entry::searching, late = ! settingUp && juce::Time::getMillisecondCounterHiRes() - began > (searching ? 300000 : 120000); if (child.isRunning() && ! late) return;
        child.kill(); const auto e = current; const auto answer = juce::JSON::parse (out.loadFileAsString());
        if (settingUp)
        {
            if (answer["error"].toString().isNotEmpty()) { e->now = Entry::failed; e->result.error = "Couldn't open it: " + answer["error"].toString(); }
            else if (answer["state"].toString().isNotEmpty()) { e->state = answer["state"].toString(); e->now = Entry::waiting; e->top = Entry::none; }
            current = nullptr; settingUp = false; rebuild(); save(); return;
        }
        if (searching)
        {
            if (answer.isObject()) e->peak = Result::fromVar (answer); else e->peak.error = late ? "It didn't finish while its settings were being tried. The rating above still counts." : "It crashed while its settings were being tried. The rating above still counts.";
            e->peak.silent = -1; if (e->peak.error.isEmpty() && e->peak.mix.isNotEmpty() && e->peak.sound >= e->result.sound) { auto* o = new juce::DynamicObject(); o->setProperty ("mix", e->peak.mix); o->setProperty ("version", e->peak.version); history.getDynamicObject()->setProperty (nameFor (*e, "m"), juce::var (o)); } e->top = e->peak.error.isEmpty() ? Entry::found : Entry::lost; return next();
        }
        if (! answer.isObject()) { e->now = Entry::failed; e->result.error = late ? "It didn't finish. It may be waiting for you to sign in or register it. Click Knobs to open it and see." : "It crashed during the test. The checker is fine, and the others carry on."; }
        else
        {
            e->result = Result::fromVar (answer); if (e->result.error.isNotEmpty()) { e->now = Entry::failed; e->result.error = "Couldn't test it: " + e->result.error; }
            else { e->now = Entry::tested; const auto name = nameFor (*e, "t"); e->before = history.hasProperty (name) ? (double) history[name] : -1.0; history.getDynamicObject()->setProperty (name, e->result.sound); }
        }
        next();
    }

    Text report() const
    {
        const auto s = setup(); Text t; t << "Plugin CPU Checker " << JUCE_APPLICATION_VERSION_STRING << "\n" << juce::SystemStats::getCpuModel().trim() << ", " << juce::SystemStats::getNumPhysicalCpus() << " cores, " << juce::SystemStats::getOperatingSystemName() << "\n" << Text (s.rate / 1000, 1) << " kHz, buffer " << s.block << ". Percent of one core.\n\n";
        for (auto& e : entries) if (e->now == Entry::tested) { const auto& r = e->result; t << e->title() << " " << r.version << " (" << e->plugin.format << (e->state.isNotEmpty() ? ", own settings" : ", as it opens") << "): " << Rating::of (r.sound) << "/10 " << Rating::word (Rating::of (r.sound)) << ", CPU " << Look::percent (r.sound) << ", worst spike " << Look::percent (r.worst) << (r.drawing >= 0 ? ", window open +" + Look::percent (r.drawing) : Text()) << ", no sound " << Look::percent (r.silent) << ", at playing speed " << Look::percent (r.live) << ", delay " << r.delay << "\n";
                if (e->top == Entry::found) { const auto& p = e->peak.sound >= r.sound ? e->peak : r; t << "    at its heaviest: " << Rating::of (p.sound) << "/10 " << Rating::word (Rating::of (p.sound)) << ", CPU " << Look::percent (p.sound) << ", worst spike " << Look::percent (p.worst) << ", at playing speed " << Look::percent (p.live) << (e->peak.how.isNotEmpty() ? ", with " + e->peak.how : Text()) << "\n"; } }
            else if (e->now == Entry::failed) t << e->title() << ": " << e->result.error << "\n";
        return t;
    }

    //============================================================================== what's remembered between launches
    static juce::File memory()
    {
        auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        folder = folder.getChildFile ("Application Support");
       #endif
        return folder.getChildFile ("All My Wavs/Plugin CPU Checker/remembered.json");
    }
    void save() const
    {
        if (practice) return;
        auto* o = new juce::DynamicObject(); juce::Array<juce::var> all;
        for (auto& e : entries) { auto v = Job { e->plugin, setup(), e->state }.toVar(); v.getDynamicObject()->setProperty ("copy", e->copy); all.add (v); }
        o->setProperty ("plugins", all); o->setProperty ("rate", rate.picked); o->setProperty ("block", block.picked); o->setProperty ("window", window.getToggleState()); o->setProperty ("history", history);
        memory().getParentDirectory().createDirectory(); memory().replaceWithText (juce::JSON::toString (juce::var (o)));
    }
    void restore()
    {
        const auto v = juce::JSON::parse (memory().loadFileAsString()); if (! v.isObject()) return;
        rate.picked = juce::jlimit (0, rate.options.size() - 1, (int) v["rate"]); block.picked = juce::jlimit (0, block.options.size() - 1, (int) v["block"]); window.setToggleState (v["window"], juce::dontSendNotification);
        if (v["history"].isObject()) history = v["history"]; if (auto* a = v["plugins"].getArray()) for (auto& p : *a) { const auto job = Job::fromVar (p); add (job.plugin, job.state, juce::jmax (1, (int) p["copy"])); }
    }

    const bool practice; Bar look; std::vector<Installed> found, shown; std::vector<std::shared_ptr<Entry>> entries; std::shared_ptr<Entry> current; bool looked = false, settingUp = false;
    Bubble bubble; juce::Point<float> pointer; double rested = 0;       // the explanations
    juce::ChildProcess child; juce::File scratch, out; double began = 0; juce::var history { new juce::DynamicObject() }; Text line;
    juce::TextEditor search; juce::ListBox list; juce::Viewport rows; juce::Component column; juce::OwnedArray<Row> views;
    Choice kind { { "Logic (AU)", "Ableton (VST3)" }, 0, "Logic uses Audio Units. Ableton can use either one." },
           rate { { "44.1", "48", "88.2", "96" }, 1, "In kHz. Match your song: in Logic it's in File > Project Settings > Audio." },
           block { { "64", "128", "256", "512", "1024" }, 3, "Match the I/O Buffer Size in Logic's or Ableton's audio settings. Smaller ones use more CPU." };
    Button window { "Window open", Button::plain, "Also measures the extra CPU each plugin uses while its window is open. That's why plugin windows pop up during a test. Turn it off for a quicker test." }, go { "Test", Button::main, "Measures each plugin exactly how it's set right now. Anything that's switched off isn't counted. To see how heavy a plugin can get, use Find the max." }, most { "Find the max", Button::plain, "Turns each plugin's knobs by itself to find its heaviest settings, and shows that as a second rating. Usually under a minute each, and quicker the next time. It can miss the very worst mix." },
           copy { "Copy results", Button::plain, "Copies all the numbers as text." }, clear { "Clear", Button::plain, "Empties the list." }, again { "Refresh", Button::plain, "Looks for plugins again, for when you've just installed one." };
};

std::unique_ptr<juce::Component> createChecker() { return std::make_unique<Checker>(); }

bool drawExample (const juce::File& file, bool filled)
{
    Checker c (true); const char* names[][3] = { { "Example Reverb", "All My Wavs", "1.5.1" }, { "Example Delay", "All My Wavs", "1.3.0" }, { "Example Tape", "All My Wavs", "1.3.1" }, { "Example Hall", "Another Maker", "4.0.5" }, { "Example Limiter", "Another Maker", "2.2.2" }, { "Example That Crashes", "Another Maker", "0.9.0" } };
    for (auto& n : names) c.found.push_back ({ "AudioUnit", n[0], n[0], n[1], n[2] }); c.looked = true; c.filter();
    if (filled)
    {
        const double sounds[] = { 1.24, 4.41, 11.6, 27.3 };
        for (int i = 0; i < 3; ++i) { c.add (c.found[(size_t) i], i == 2 ? "x" : ""); auto& e = *c.entries.back(); e.now = Entry::tested; e.result.sound = sounds[i]; e.result.worst = sounds[i] * 1.7; e.result.drawing = i == 1 ? 0.31 : 1.9; e.result.silent = sounds[i] * 0.4; e.result.delay = i * 64; if (i == 0) e.before = 1.61; if (i > 0) { e.top = Entry::found; e.peak.sound = i == 1 ? 9.7 : 17.2; e.peak.worst = i == 1 ? 11.2 : 24.8; e.peak.silent = -1; } }
        c.add (c.found[5]); c.entries.back()->now = Entry::failed; c.entries.back()->result.error = "It crashed during the test. The checker is fine, and the others carry on."; c.add (c.found[4]); c.entries.back()->now = Entry::testing;
    }
    c.rebuild(); const auto picture = c.createComponentSnapshot (c.getLocalBounds(), true, 2); file.deleteFile(); juce::FileOutputStream s (file); return s.openedOk() && juce::PNGImageFormat().writeImageToStream (picture, s);
}
