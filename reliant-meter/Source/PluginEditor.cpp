#include "PluginEditor.h"
#include "AllMyWavs.h"

using juce::Justification;

//============================================================================== look
void DarkLook::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool)
{
    g.setColour (Look::faint.withAlpha (over ? 1.0f : 0.6f));
    for (float i : { 0.35f, 0.65f }) g.drawLine ((float) w * i, (float) h, (float) w, (float) h * i, 1.2f);
}

static juce::TextLayout hintLayout (const juce::String& words)
{
    juce::AttributedString text; text.setLineSpacing (3); text.append (words, Look::font (13), Look::ink);
    juce::TextLayout layout; layout.createLayout (text, 260); return layout;
}

juce::Rectangle<int> DarkLook::getTooltipBounds (const juce::String& words, juce::Point<int> mouse, juce::Rectangle<int> area)
{
    const auto layout = hintLayout (words); const int w = (int) std::ceil (layout.getWidth()) + 28, h = (int) std::ceil (layout.getHeight()) + 22;
    const bool under = mouse.y < area.getCentreY();
    return juce::Rectangle<int> (mouse.x - w / 2, under ? mouse.y + 22 : mouse.y - h - 14, w, h).constrainedWithin (area.reduced (8));
}

void DarkLook::drawTooltip (juce::Graphics& g, const juce::String& words, int w, int h)
{
    const auto box = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f);
    g.setColour (juce::Colour (0xf50a1417)); g.fillRoundedRectangle (box, 9);
    g.setColour (Look::teal.withAlpha (0.5f)); g.drawRoundedRectangle (box, 9, 1);
    hintLayout (words).draw (g, { 14, 11, (float) w - 24, (float) h - 18 });
}

//============================================================================== buttons
Tabs::Tabs() { setSize (336, 32); setMouseCursor (juce::MouseCursor::PointingHandCursor); setTitle ("View"); }

void Tabs::paint (juce::Graphics& g)
{
    const char* names[] = { "Spectrum", "Cloud", "Wave" };
    for (int i = 0; i < 3; ++i)
    {
        const auto pill = juce::Rectangle<float> (104, 30).withCentre ({ 56 + 112.0f * (float) i, 16 });
        if (i == view) { g.setColour (Look::teal.withAlpha (0.16f)); g.fillRoundedRectangle (pill, 15); g.setColour (juce::Colour (0x8c46d7eb)); g.drawRoundedRectangle (pill, 15, 1); }
        g.setColour (i == view ? juce::Colour (0xffc9f8ff) : i == over ? Look::ink : juce::Colour (0xff74898e)); g.setFont (Look::font (14, i == view)); g.drawText (names[i], pill, Justification::centred, false);
    }
}

Icon::Icon (Kind k, const juce::String& title, const juce::String& hint) : Button (title), kind (k) { setTitle (title); setTooltip (hint); setMouseCursor (juce::MouseCursor::PointingHandCursor); setWantsKeyboardFocus (false); }

void Icon::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto c = getLocalBounds().toFloat().getCentre(); juce::Path p;
    if (kind == again)
    {
        g.setColour (down ? Look::bright : over ? Look::ink : Look::faint);
        p.addCentredArc (c.x, c.y, 5, 5, 0, 0.67f, 5.97f, true); g.strokePath (p, juce::PathStrokeType (1.5f));
        juce::Path tip; tip.addTriangle (c.x + 0.2f, c.y - 7.9f, c.x + 5.4f, c.y - 4.1f, c.x - 0.4f, c.y - 1.5f); g.fillPath (tip); return;
    }
    const float s = 8, l = 5;
    for (float u : { -1.0f, 1.0f }) for (float v : { -1.0f, 1.0f })
    {
        const juce::Point<float> corner (c.x + u * (kind == grow ? s : s - l), c.y + v * (kind == grow ? s : s - l)); const float way = kind == grow ? -l : l;
        p.startNewSubPath (corner.translated (u * way, 0)); p.lineTo (corner); p.lineTo (corner.translated (0, v * way));
    }
    g.setColour (down ? Look::bright : over ? Look::ink : Look::soft); g.strokePath (p, juce::PathStrokeType (1.6f));
}

//============================================================================== numbers
namespace
{
const float starts[] { 32, 392, 572, 752, 962 };
juce::String number (float v) { return v <= -60 ? juce::String::fromUTF8 ("\xe2\x80\x93") : (v <= -0.05f ? juce::String::fromUTF8 ("\xe2\x88\x92") : v >= 0.05f ? juce::String ("+") : juce::String()) + juce::String (std::abs (v), 1); }
}

Strip::Strip (Meter& m) : meter (m)
{
    addAndMakeVisible (startOver); startOver.onClick = [this] { meter.startOver = true; shown.whole = -70; shown.peak = moving.peak = Meter::none; repaint(); };
    setOpaque (true); setSize (1200, 160);
}

juce::String Strip::getTooltip()
{
    const auto x = (float) getMouseXYRelative().x;
    if (x < starts[1] - 20) return "LUFS is how loud the song sounds. Whole song counts from when you pressed start over. Many streaming apps play songs at about -14.";
    if (x < starts[2] - 20) return "True Peak is the highest the sound has reached, also between samples. It turns red over 0, where it can distort.";
    if (x < starts[3] - 20) return "Punch is the room between the loudest hits and the average. The lower it is, the more squashed the mix.";
    if (x < starts[4] - 20) return "Mono Check shows what happens on a phone or a club speaker. On the red side, part of the song disappears.";
    return "Width shows how wide the lows, mids and highs are. Lows turn red when the bass is too wide.";
}

void Strip::step (float seconds, bool settle)
{
    const float level = meter.level;
    heard = level > -70;
    calmMono += (meter.mono - calmMono) * (settle ? 1 : 1 - std::exp (-seconds / 0.8f));
    sinceText += seconds; sinceDrawn += seconds;
    const float go = settle ? 1 : 1 - std::exp (-seconds / 0.08f);
    moving.mono += ((heard ? meter.mono.load() : 1) - moving.mono) * go; moving.peak = meter.truePeak; moving.punch += ((meter.punch > 0 ? meter.punch.load() : 0) - moving.punch) * go;
    for (int b = 0; b < 3; ++b) moving.width[b] += (meter.width[b] - moving.width[b]) * go;
    if (sinceText >= 1 / 6.0f || settle) { shown.now = meter.now; shown.three = meter.threeSeconds; if (! meter.startOver) shown.whole = meter.whole; shown.punch = meter.punch; shown.peak = moving.peak; shown.mono = calmMono; sinceText = 0; }
    if (sinceDrawn >= 1 / 31.0f || settle) { sinceDrawn = 0; repaint(); }
}

void Strip::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff050809));
    g.setColour (juce::Colour (0x2178bec8)); g.fillRect (0, 0, getWidth(), 1); for (int i = 1; i < 5; ++i) g.fillRect (starts[i] - 20, 26.0f, 1.0f, 108.0f);
    const auto text = [&] (const juce::String& s, float x, float base, const juce::Font& f, juce::Colour c, bool right = false)
    {
        g.setFont (f); g.setColour (c); const float w = 200; g.drawText (s, juce::Rectangle<float> (right ? x - w : x, base - f.getAscent(), w, f.getHeight()), right ? Justification::topRight : Justification::topLeft, false);
        return juce::TextLayout::getStringWidth (f, s);
    };
    const auto head = [&] (int i, const char* s) { text (s, starts[i], 38, Look::font (12, true, 0.09f), Look::dim); };
    const auto cap = [&] (const char* s, float x, juce::Colour c = Look::dim, bool right = false, float y = 126) { text (s, x, y, Look::font (13), c, right); };
    const auto value = [&] (float v, float x, float size, juce::Colour c, bool unit) { const float w = text (number (v), x, 88, Look::font (size), c); if (unit) text ("dB", x + w + 6, 88, Look::font (14), Look::dim); };
    const auto groove = [&] (float x, float w, float part, juce::Colour c) { g.setColour (Look::groove); g.fillRoundedRectangle (x, 101, w, 4, 2); g.setColour (c); g.fillRoundedRectangle (x, 101, std::max (4.0f, w * juce::jlimit (0.0f, 1.0f, part)), 4, 2); };

    head (0, "LUFS"); value (shown.whole, 32, 46, Look::bright, false); cap ("Whole song", 32); value (shown.three, 172, 30, Look::ink, false); cap ("Last 3 sec", 172); value (shown.now, 272, 30, Look::ink, false); cap ("Right now", 272);

    const bool over = shown.peak >= 0.05f; const auto alarm = over ? Look::red : Look::dim;
    head (1, "TRUE PEAK"); value (shown.peak, starts[1], 30, over ? Look::red : Look::ink, true); groove (starts[1], 136, (moving.peak + 24) / 24, over ? Look::red : Look::teal); cap (over ? "Too hot" : "Safe", starts[1], alarm);

    head (2, "PUNCH");
    { const float w = text (shown.punch < 0 ? number (Meter::none) : juce::String (shown.punch, 1), starts[2], 88, Look::font (30), Look::ink); text ("dB", starts[2] + w + 6, 88, Look::font (14), Look::dim); }
    groove (starts[2], 136, (moving.punch - 2) / 14, Look::teal); cap ("Squashed", starts[2]); cap ("Punchy", starts[2] + 136, Look::dim, true);

    const bool bad = shown.mono < 0; const float mx = starts[3];
    head (3, "MONO CHECK"); text (! heard ? number (Meter::none) : juce::String (bad ? "Will disappear" : shown.mono < 0.35f ? "Careful" : "Safe"), mx, 80, Look::font (22), bad && heard ? Look::red : Look::ink);
    juce::ColourGradient c (juce::Colour (0xff7a2222), mx, 0, Look::teal, mx + 167, 0, false); c.addColour (0.48, juce::Colour (0xff2b1f22)); c.addColour (0.6, juce::Colour (0xff0b3b44));
    g.setGradientFill (c); g.fillRoundedRectangle (mx, 101, 167, 4, 2); g.setColour (juce::Colours::white.withAlpha (heard ? 1.0f : 0.35f)); g.fillRoundedRectangle (mx + 167 * (moving.mono + 1) / 2 - 2, 95, 4, 16, 2);
    cap ("Vanishes", mx); cap ("Solid", mx + 167, Look::dim, true);

    head (4, "WIDTH"); const char* names[] = { "Highs", "Mids", "Lows" }; const juce::Colour shades[] { juce::Colour (0xffdffcff), juce::Colour (0xff2fd3e8), juce::Colour (0xff0093aa) };
    for (int i = 0; i < 3; ++i)
    {
        const float y = 66 + 28 * (float) i, v = moving.width[2 - i], w = std::max (5.0f, 128 * juce::jlimit (0.0f, 1.0f, v * 1.15f));
        cap (names[i], starts[4], Look::dim, false, y + 4.5f); g.setColour (Look::groove); g.fillRoundedRectangle (1028, y - 3, 140, 6, 3);
        g.setColour (i == 2 && v > 0.3f ? Look::red : shades[i]); g.fillRoundedRectangle (1098 - w / 2, y - 3, w, 6, 3);
    }
}

//============================================================================== full screen
FullScreen::FullScreen (Scene& s, juce::LookAndFeel& l) : stage (s, true)
{
    setLookAndFeel (&l); setOpaque (true); setWantsKeyboardFocus (true); setTitle ("Reliant Meter");
    addAndMakeVisible (stage); addChildComponent (tabs); addChildComponent (leave);
    tabs.picked = [this] (int v) { if (pick) pick (v); }; leave.onClick = [this] { if (close) close(); };
    tabs.addMouseListener (this, true); leave.addMouseListener (this, true);
}

void FullScreen::resized()          // the design is 720 high and as wide as the screen allows
{
    if (getHeight() < 1) return;
    const float k = (float) getHeight() / 720; const int w = juce::roundToInt ((float) getWidth() / k);
    for (auto* c : std::initializer_list<juce::Component*> { &stage, &tabs, &leave }) c->setTransform (juce::AffineTransform::scale (k));
    stage.setBounds (0, 0, w, 720); leave.setBounds (w - 72, 40, 40, 32); tabs.setTopLeftPosition (w - 88 - tabs.getWidth(), 40);
}

bool FullScreen::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (close) close(); return true; }
    for (int i = 0; i < 3; ++i) if (k.getTextCharacter() == '1' + i || k.getKeyCode() == '1' + i) { if (pick) pick (i); return true; }
    if (k == juce::KeyPress::rightKey || k == juce::KeyPress::leftKey) { if (pick) pick ((tabs.view + (k == juce::KeyPress::rightKey ? 1 : 2)) % 3); return true; }
    return false;
}

void FullScreen::mouseMove (const juce::MouseEvent& e)
{
    const auto p = e.getScreenPosition(); if (p == lastMouse) return;      // some hosts repeat the last move
    lastMouse = p; idle = 0; showButtons (true);
}

void FullScreen::showButtons (bool on)
{
    if (on == leave.isVisible()) return;
    tabs.setVisible (on); leave.setVisible (on); setMouseCursor (on ? juce::MouseCursor::NormalCursor : juce::MouseCursor::NoCursor);
}

void FullScreen::step (float seconds)
{
    idle += seconds; if (idle > 2.2f && ! tabs.isMouseOver (true) && ! leave.isMouseOver (true)) showButtons (false);
    stage.fade (seconds); stage.repaint();
}

//============================================================================== window
void ReliantEditor::Page::paintOverChildren (juce::Graphics& g)
{
    if (! g.getClipBounds().intersects (juce::Rectangle<int> (0, 0, wide, 64))) return;
    static const auto name = [] { auto p = juce::Drawable::parseSVGPath (AllMyWavs::outline); p.setUsingNonZeroWinding (false); return p; }();
    g.setColour (Look::soft); g.setFont (Look::font (14, true)); g.drawText ("Reliant Meter", 32, 20, 200, 20, Justification::centredLeft, false);
    g.setColour (juce::Colour (0xff5b7075)); g.fillPath (name, name.getTransformToScaleToFit (juce::Rectangle<float> (1028, 22, 94, 16), true));
}

ReliantEditor::ReliantEditor (ReliantProcessor& p) : AudioProcessorEditor (p), proc (p), scene (p.meter), stage (scene, false), strip (p.meter)
{
    setLookAndFeel (&look); setOpaque (true); addAndMakeVisible (page); page.setSize (wide, high);
    page.addAndMakeVisible (stage); stage.setBounds (0, 0, wide, 560);
    page.addAndMakeVisible (tabs); tabs.setTopLeftPosition (wide / 2 - tabs.getWidth() / 2, 14); tabs.picked = [this] (int v) { choose (v); };
    page.addAndMakeVisible (grow); grow.setBounds (1140, 14, 32, 32); grow.onClick = [this] { openFullScreen(); };
    page.addAndMakeVisible (strip); strip.setTopLeftPosition (0, 560);
    hints = std::make_unique<juce::TooltipWindow> (&page, 500);
    stage.choose (proc.view, true); tabs.show (proc.view);
    setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) wide / high);
    setResizeLimits (narrowest, narrowest * high / wide, widest, widest * high / wide);
    const int w = proc.windowWidth; setSize (w, w * high / wide);
    follow (*this);
}

ReliantEditor::~ReliantEditor() { frames.reset(); big.reset(); hints.reset(); setLookAndFeel (nullptr); }

void ReliantEditor::resized() { page.setTransform (juce::AffineTransform::scale ((float) getWidth() / wide)); proc.windowWidth = getWidth(); }

void ReliantEditor::follow (juce::Component& c) { frames = std::make_unique<juce::VBlankAttachment> (&c, [this] { tick(); }); }

void ReliantEditor::tick()
{
    // Up to 60 pictures a second. 30 where the screen is so big that drawing one takes long.
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001, gap = (big ? big->stage : stage).lastPaint > 12 ? 1 / 30.0 : 1 / 60.0;
    if (now - last < gap * 0.85) return;
    const auto seconds = (float) juce::jlimit (0.0, 0.1, now - last); last = now; step (seconds);
}

void ReliantEditor::step (float seconds)
{
    scene.step (seconds);
    if (proc.view != tabs.view) choose (proc.view);         // another song or an undo
    if (big) big->step (seconds); else { stage.fade (seconds); stage.repaint(); strip.step (seconds); }
}

void ReliantEditor::choose (int v)
{
    proc.view = v; stage.choose (v, big != nullptr); tabs.show (v);
    if (big) { big->stage.choose (v); big->tabs.show (v); }
}

void ReliantEditor::openFullScreen()
{
    if (big) return;
    const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()); if (display == nullptr) return;
    big = std::make_unique<FullScreen> (scene, look);
    big->pick = [this] (int v) { choose (v); };
    big->close = [safe = juce::Component::SafePointer<ReliantEditor> (this)] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeFullScreen(); }); };
    big->stage.choose (proc.view, true); big->tabs.show (proc.view);
    // Above the menu bar and the dock, without changing anything about the host's own windows.
    big->setAlwaysOnTop (true); big->setBounds (display->logicalBounds.toNearestInt());
    big->addToDesktop (juce::ComponentPeer::windowIsTemporary); big->setBounds (display->logicalBounds.toNearestInt());
    big->setVisible (true); big->toFront (true); big->grabKeyboardFocus(); follow (*big);
}

void ReliantEditor::closeFullScreen() { if (! big) return; follow (*this); big.reset(); strip.step (0, true); }
