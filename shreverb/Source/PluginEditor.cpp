#include "PluginEditor.h"
#include "AllMyWavs.h"
#include <BinaryData.h>

namespace Colours = juce::Colours;

using juce::Justification; using juce::Rectangle;

//============================================================================== look
juce::Font Look::font (float size)
{
    static const auto face = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratSemiBold_ttf, BinaryData::MontserratSemiBold_ttfSize);
    return juce::Font (juce::FontOptions (face).withPointHeight (size));
}

Look::Look()
{
    setColour (juce::PopupMenu::textColourId, juce::Colour (0xffeae4e6)); setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0x26ffffff));
    setColour (juce::PopupMenu::highlightedTextColourId, Colours::white); setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff211a1e));
}

void Look::drawPopupMenuBackground (juce::Graphics& g, int w, int h) { g.fillAll (juce::Colour (0xff211a1e)); g.setColour (juce::Colour (0x30ffffff)); g.drawRect (0, 0, w, h); }

void Look::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool)
{
    g.setColour (Colours::white.withAlpha (over ? 0.8f : 0.35f)); for (float i : { 0.35f, 0.65f }) g.drawLine ((float) w * i, (float) h, (float) w, (float) h * i, 1.2f);
}

static juce::TextLayout hintLayout (const juce::String& words)
{
    juce::AttributedString text; text.setLineSpacing (3); text.append (words, Look::font (13), juce::Colour (0xfff2ecee)); juce::TextLayout layout; layout.createLayout (text, 270); return layout;
}

Rectangle<int> Look::getTooltipBounds (const juce::String& words, juce::Point<int> mouse, Rectangle<int> area)
{
    const auto layout = hintLayout (words); const int w = (int) std::ceil (layout.getWidth()) + 28, h = (int) std::ceil (layout.getHeight()) + 22;
    return Rectangle<int> (mouse.x - w / 2, mouse.y < area.getCentreY() ? mouse.y + 22 : mouse.y - h - 14, w, h).constrainedWithin (area.reduced (8));
}

void Look::drawTooltip (juce::Graphics& g, const juce::String& words, int w, int h)
{
    const auto box = Rectangle<int> (w, h).toFloat().reduced (0.5f); g.setColour (juce::Colour (0xf5181215)); g.fillRoundedRectangle (box, 9); g.setColour (juce::Colour (0x40ffffff)); g.drawRoundedRectangle (box, 9, 1);
    hintLayout (words).draw (g, { 14, 11, (float) w - 24, (float) h - 18 });
}

static void words (juce::Graphics& g, const juce::String& s, float size, float x, float middle, float alpha, Justification just = Justification::centred)
{
    const float w = 400; g.setFont (Look::font (size)); g.setColour (Colours::white.withAlpha (alpha));
    g.drawText (s, Rectangle<float> (just.testFlags (Justification::left) ? x : just.testFlags (Justification::right) ? x - w : x - w / 2, middle - 25, w, 50), just.testFlags (Justification::left) ? Justification::centredLeft : just.testFlags (Justification::right) ? Justification::centredRight : Justification::centred, false);
}

static void lamp (juce::Graphics& g, float x, float y, float r, float line, float on, float alpha = 1)
{
    if (on > 0) { juce::ColourGradient glow (Colours::white.withAlpha (0.45f * on * alpha), x, y, Colours::transparentWhite, x + r * 2.4f, y, true); g.setGradientFill (glow); g.fillEllipse (x - r * 2.4f, y - r * 2.4f, r * 4.8f, r * 4.8f); g.setColour (Colours::white.withAlpha (on * alpha)); g.fillEllipse (x - r, y - r, 2 * r, 2 * r); }
    g.setColour (Colours::white.withAlpha (alpha)); g.drawEllipse (x - r + line / 2, y - r + line / 2, 2 * r - line, 2 * r - line, line);
}

//============================================================================== knobs and switches
Knob::Knob (const juce::String& name, const juce::String& hint, float r) : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox), radius (r)
{
    setName (name); setTitle (name); setTooltip (hint); setMouseDragSensitivity (260); setVelocityBasedMode (false); setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true); setPopupMenuEnabled (false);
    if (radius == 0) { setSliderStyle (juce::Slider::RotaryVerticalDrag); setMouseDragSensitivity ((int) (2 * Plan::dialReach)); }        // it follows the mouse one to one
}

// What's written on a knob that comes up shows once it stands free, its name as it lands.
static float ease (float a, float b, float x) { const float t = juce::jlimit (0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3 - 2 * t); }
static float markSeen (float rise) { return ease (0.4f, 0.9f, rise); }
static float nameSeen (float rise) { return ease (0.86f, 1.0f, rise); }

void Knob::place (float x, float y) { if (radius == 0) { setBounds (Rectangle<float> (x - 63, y - Plan::sizeR - 6, 126, 2 * Plan::sizeR + 92).toNearestInt()); return; } const float side = radius > 90 ? 160.0f : radius < 40 ? 60.0f : 75.0f, below = radius > 90 ? 130.0f : radius < 40 ? 50.0f : 78.0f; setBounds (Rectangle<float> (x - side, y - radius - 4, 2 * side, 2 * radius + below).toNearestInt()); }
bool Knob::hitTest (int x, int y) { if (radius == 0) return std::abs (x - getWidth() / 2) < 52; const float cx = (float) getWidth() / 2, cy = radius + 4; return std::hypot ((float) x - cx, (float) y - cy) < radius + 4 || (std::abs ((float) x - cx) < radius && (float) y > cy); }

void Knob::paint (juce::Graphics& g)
{
    if (radius == 0) { const float x = (float) getWidth() / 2, y = 2 * Plan::sizeR + 6 + 38, see = dim; words (g, getName(), 21, x, y, see); words (g, getTextFromValue (getValue()), 17, x, y + 28, see * 0.92f); return; }        // the cap itself is in the picture
    const bool large = radius > 90, little = radius < 40; const float x = (float) getWidth() / 2, y = radius + 4, a = juce::degreesToRadians (-135.0f + 270.0f * (float) valueToProportionOfLength (getValue())), s = std::sin (a), c = -std::cos (a), see = dim * nameSeen (rise);
    juce::Path pointer; pointer.startNewSubPath (x + s * radius * 0.52f, y + c * radius * 0.52f); pointer.lineTo (x + s * radius * 0.8f, y + c * radius * 0.8f);
    g.setColour (Colours::white.withAlpha (0.93f * dim * markSeen (rise))); g.strokePath (pointer, juce::PathStrokeType (large ? 8.0f : little ? 4.0f : 5.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float name = y + radius + (large ? 38.0f : little ? 18.0f : 30.0f), value = name + (large ? 36.0f : little ? 19.0f : 28.0f);
    const auto number = getTextFromValue (getValue());        // nothing under a cut that cuts nothing
    words (g, getName(), large ? 27.0f : little ? 17.0f : 21.0f, x, name, see); if (number != "Off") words (g, number, large ? 22.0f : little ? 15.0f : 17.0f, x, value, see * 0.92f);
}

Switch::Switch (Kind k, const juce::String& name, const juce::String& hint) : juce::Button (name), kind (k) { setClickingTogglesState (true); setTooltip (hint); setTitle (name); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

void Switch::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat(); const bool lit = getToggleState(); const float see = isEnabled() ? 1.0f : 0.45f;
    if (kind == dot) lamp (g, r.getCentreX(), r.getCentreY(), over ? 7.0f : 6.0f, 2, lit ? 1.0f : 0.0f, lit || over ? 1.0f : 0.7f);
    else if (kind == big) lamp (g, r.getCentreX(), r.getCentreY(), over ? 8.0f : 7.0f, 2, lit ? 1.0f : 0.0f, see);
    else if (kind == pill)
    {
        g.setColour (Colours::white.withAlpha (over ? 0.8f : 0.5f)); g.drawRoundedRectangle (r.reduced (1), r.getHeight() / 2 - 1, 1.5f);
        lamp (g, 24, r.getCentreY(), 5, 1.5f, lit ? 1.0f : 0.0f, lit ? 1.0f : 0.7f); words (g, getName(), 17, 38, r.getCentreY(), lit ? 1.0f : 0.6f, Justification::left);
    }
    else
    {
        g.setColour (Colours::white.withAlpha (see * (lit ? 1.0f : over ? 0.8f : 0.55f))); if (lit) g.fillRoundedRectangle (r.reduced (1), r.getHeight() / 2 - 1); else g.drawRoundedRectangle (r.reduced (1), r.getHeight() / 2 - 1, 1.5f);
        if (lit) g.setColour (ink); g.setFont (Look::font (15)); g.drawText (getName(), r, Justification::centred, false);
    }
}

//============================================================================== tabs and presets
void ShReverbEditor::Tab::paint (juce::Graphics& g) { words (g, name, 21, 60, (float) getHeight() / 2, front ? 1.0f : isMouseOver() ? 0.85f : 0.62f, Justification::left); }

void ShReverbEditor::PresetBar::paint (juce::Graphics& g)
{
    const float y = (float) getHeight() / 2, w = (float) getWidth(); const bool over = isMouseOver(); g.setColour (Colours::white.withAlpha (over ? 1.0f : 0.85f));
    for (float side : { -1.0f, 1.0f }) { const float x = side < 0 ? 12 : w - 12; juce::Path p; p.startNewSubPath (x - side * 3, y - 7); p.lineTo (x + side * 4, y); p.lineTo (x - side * 3, y + 7); g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded)); }
    words (g, shown, 18, w / 2, y, over ? 1.0f : 0.9f);
}

void ShReverbEditor::PresetBar::mouseDown (const juce::MouseEvent& e) { if (e.x < 34) move (-1); else if (e.x > getWidth() - 34) move (1); else menu(); }
void ShReverbEditor::PresetBar::move (int by) { const int t = owner.proc.tab; const int was = owner.proc.presetOf (t); owner.proc.choosePreset (t, was < 0 && by < 0 ? presetCount - 1 : (was + by + presetCount) % presetCount); }
void ShReverbEditor::PresetBar::menu()
{
    juce::PopupMenu m; m.setLookAndFeel (&owner.look); const int t = owner.proc.tab; m.addSectionHeader (juce::String (ID::roomNames[t]) + " presets");
    for (int i = 0; i < presetCount; ++i) m.addItem (i + 1, presets[t][(size_t) i].name, true, i == owner.proc.presetOf (t));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withParentComponent (&owner).withStandardItemHeight (26), [safe = juce::Component::SafePointer<PresetBar> (this), t] (int i) { if (safe != nullptr && i > 0) safe->owner.proc.choosePreset (t, i - 1); });
}

//============================================================================== window
static juce::String apostrophe (const char* s) { return juce::String (s).replace ("'", juce::String::fromUTF8 ("\xe2\x80\x99")); }

ShReverbEditor::ShReverbEditor (ShReverbProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look); addAndMakeVisible (page); page.setSize (Plan::wide, Plan::high);

    const char* what[] = { "Shadow: a short plate that stays right beside the sound. For vocals and drums.", "Shade: a lush, slowly moving hall. For almost anything.", "Sheen: a very long reverb that glows an octave higher. For pads, guitars and big moments." };
    const char* sizes[] = { "How long the reverb lasts, from 0.1 to 1.8 seconds.", "How long the reverb lasts, from 0.6 to 15 seconds.", "How long the reverb lasts, from 2 to 30 seconds." };
    for (int i = 0; i < 3; ++i)
    {
        auto& t = tabs[i]; t.name = ID::roomNames[i]; t.setTitle (t.name); t.setTooltip (what[i]); t.setMouseCursor (juce::MouseCursor::PointingHandCursor); t.pick = [this, i] { pick (i); }; page.addAndMakeVisible (t); t.setBounds ((int) (Plan::tabX (i) - Plan::tabHalf), 28, 2 * (int) Plan::tabHalf, 56);
        on[i] = std::make_unique<Switch> (Switch::dot, juce::String (ID::roomNames[i]) + " On", juce::String ("Turns ") + ID::roomNames[i] + " on or off. All three can play at once."); page.addAndMakeVisible (*on[i]); on[i]->setBounds ((int) Plan::tabX (i) - 65, 40, 32, 32);
        clicks.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, ID::of (i, ID::on), *on[i]));

        add (i, ID::of (i, ID::size), "Size", sizes[i], Plan::sizeR).place (Plan::sizeX, Plan::sizeY);
        std::vector<Knob*> row;
        row.push_back (&add (i, ID::of (i, ID::delay), "Delay", "How long the reverb waits before it starts."));
        row.push_back (&add (i, ID::of (i, ID::color), "Color", "Cold is darker and fuller. Warm is brighter and thinner."));
        row.push_back (&add (i, ID::of (i, ID::duck), i == 2 ? "Duck" : "Duck Dry", i == 2 ? "Turns this reverb down while the dry sound or the other reverbs are playing, and lets it back up in the gaps. Pick which below." : "Turns this reverb down while the dry sound is playing, and lets it back up in the gaps."));
        row.push_back (&add (i, ID::of (i, ID::move), "Move", "How much the reverb drifts and swirls."));
        row.push_back (&add (i, ID::of (i, ID::presence), "Presence", i == 0 ? "Brings the reverb closer: evens it out, a little more clarity, a little less mud, and stronger first bounces." : "Brings the reverb closer: evens it out, a little more clarity and a little less mud."));
        if (i == 2) row.push_back (nullptr);        // Drone
        // The two cuts, small, one above the other beside the first dial.
        cuts[i][0] = &add (i, ID::of (i, ID::highCut), "High Cut", "Gently takes the highs out of this reverb, from here up. All the way right cuts nothing.", Plan::cutR); cuts[i][0]->place (Plan::cutX (i), Plan::cutY (0));
        cuts[i][1] = &add (i, ID::of (i, ID::lowCut), "Low Cut", "Gently takes the lows out of this reverb, from here down. All the way left cuts nothing.", Plan::cutR); cuts[i][1]->place (Plan::cutX (i), Plan::cutY (1));
        int d = 0; const auto dial = [&] (const juce::String& id, const char* name, const char* hint) { auto& k = add (i, id, name, hint, 0); k.place (Plan::dialX (i, d), Plan::sizeY); dials[i][d++] = &k; };
        if (i == 2) dial (ID::sheen, "Sheen", "How much of the reverb climbs an octave higher, over and over.");
        dial (ID::of (i, ID::width), "Width", "Spreads the reverb wider. 0% is its normal width, 100% is as wide as it goes.");
        dial (ID::of (i, ID::mix), "Mix", "From only your sound to only reverb. With more than one reverb on, your sound follows the highest Mix.");
        for (int n = 0; n < (int) row.size(); ++n) if (row[(size_t) n] != nullptr) row[(size_t) n]->place (Plan::knobX (i, n), Plan::rowY);
    }

    const auto button = [this] (std::unique_ptr<Switch>& b, Switch::Kind k, const char* id, const char* name, const char* hint, Rectangle<int> at) { b = std::make_unique<Switch> (k, name, hint); page.addAndMakeVisible (*b); b->setBounds (at); clicks.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, *b)); };
    const int dx = juce::roundToInt (Plan::knobX (2, Plan::droneAt)), cx = juce::roundToInt (Plan::knobX (2, 2));
    button (dry, Switch::pill, ID::dry, "Dry", "Lets your own sound through. How much is up to Mix. Turn it off when the plug-in is on a send.", { 878, 38, 96, 36 });
    button (drone, Switch::big, ID::drone, "Drone", "Holds the sound that's ringing right now until you click it again.", { dx - 42, (int) Plan::rowY - 42, 84, 84 });
    button (duckDry, Switch::chip, ID::duckDry, "Dry", "Sheen gets out of the way of the dry sound.", { cx - 76, 846, 54, 32 });
    button (duckReverbs, Switch::chip, ID::duckReverbs, "Reverbs", "Sheen gets out of the way of Shadow and Shade.", { cx - 16, 846, 92, 32 });

    page.addAndMakeVisible (presetBar); presetBar.setBounds (1196, 34, 264, 44); presetBar.setMouseCursor (juce::MouseCursor::PointingHandCursor); presetBar.setTitle ("Presets"); presetBar.setTooltip ("Presets for this tab only. The arrows step through them, the name opens the list.");
    hints = std::make_unique<juce::TooltipWindow> (this, 700); hints->setLookAndFeel (&look);

    show (proc.tab); watcher.start (codeValues(), clock()); step();
    // A dial is part of the picture, so it's drawn the moment it moves and not when the timer gets to it.
    for (auto& room : dials) for (auto* d : room) if (d != nullptr) d->onValueChange = [this] { if (isShowing() && juce::Time::getMillisecondCounterHiRes() - drawnAt > 7) step(); };
    setResizable (true, true); if (auto* c = getConstrainer()) { c->setFixedAspectRatio ((double) Plan::wide / Plan::high); c->setSizeLimits (narrowest, narrowest * Plan::high / Plan::wide, widest, widest * Plan::high / Plan::wide); }
    setSize (usual, usual * Plan::high / Plan::wide);
    startTimerHz (60);
    frames = std::make_unique<juce::VBlankAttachment> (this, [this] { if ((isRevealing() || goingBack.on) && juce::Time::getMillisecondCounterHiRes() - drawnAt > 12) step(); });
}

ShReverbEditor::~ShReverbEditor() { stopTimer(); frames = nullptr; if (goingBack.on) goBack (99); hints = nullptr; turns.clear(); clicks.clear(); setLookAndFeel (nullptr); }

Knob& ShReverbEditor::add (int room, const juce::String& id, const juce::String& name, const juce::String& hint, float radius)
{
    auto k = std::make_unique<Knob> (name, hint, radius); auto& r = *k; page.addChildComponent (r);
    turns.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, r));
    auto* p = proc.apvts.getParameter (id); r.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    rooms[room].all.push_back (std::move (k)); return r;
}

void ShReverbEditor::resized() { if (light.scaleNow() > 0) resizedAt = juce::Time::getMillisecondCounterHiRes(); page.setTransform (juce::AffineTransform::scale ((float) getWidth() / Plan::wide)); }

void ShReverbEditor::show (int t)
{
    proc.tab = t;
    for (int i = 0; i < 3; ++i) { tabs[i].front = i == t; tabs[i].repaint(); for (auto& k : rooms[i].all) k->setVisible (i == t); }
    for (auto* b : { drone.get(), duckDry.get(), duckReverbs.get() }) if (b != nullptr) b->setVisible (t == 2);
    if (drone != nullptr) lift();
}

//============================================================================== the secret
static Rectangle<int> droneWords() { return Rectangle<float> (Plan::knobX (2, Plan::droneAt) - 80, 776, 160, 68).toNearestInt(); }

void ShReverbEditor::lookForCode()
{
    const double now = clock(); if (goingBack.on) goBack (now - goingBack.since);
    if (Secret::isFound() || ! watcher.update (codeValues(), now, isMouseButtonDownAnywhere())) return;
    Secret::setFound(); proc.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withParameterInfoChanged (true));
    revealing = true; for (bool& r : risen) r = false;
    goingBack.on = true; goingBack.since = now; goingBack.home = watcher.whereTheyWere(); goingBack.last = codeValues();
    for (size_t i = 0; i < CodeWatcher::size; ++i) { goingBack.held[i] = true; codeKnob (i)->beginChangeGesture(); }
}

// Three huge reverbs at full Mix would bury the song, so Size and Mix go back to where they were while the rest comes up.
void ShReverbEditor::goBack (double seconds)
{
    const float t = ease (0, 1.5f, (float) seconds); bool any = false;
    for (size_t i = 0; i < CodeWatcher::size; ++i)
    {
        if (! goingBack.held[i]) continue; auto* knob = codeKnob (i);
        const bool taken = std::abs (knob->getValue() - goingBack.last[i]) > 0.005f;         // somebody turned it meanwhile, so it's theirs
        if (! taken) { knob->setValueNotifyingHost (1 + (goingBack.home[i] - 1) * t); goingBack.last[i] = knob->getValue(); }
        if (taken || t >= 1) { goingBack.held[i] = false; knob->endChangeGesture(); } else any = true;
    }
    goingBack.on = any;
}

// How far the hidden ones stand out of the surface right now: High Cut, Low Cut, Drone.
std::array<float, 3> ShReverbEditor::heights (int t)
{
    std::array<float, 3> up { 1, 1, 1 };
    if (! Secret::isFound())
    {
        // One that a song already uses is there anyway, or nobody could turn it off again.
        const auto uses = [this] (const juce::String& id) { auto* p = proc.apvts.getParameter (id); return std::abs (p->getValue() - p->getDefaultValue()) > 0.001f; };
        inUse[t][0] = inUse[t][0] || uses (ID::of (t, ID::highCut)); inUse[t][1] = inUse[t][1] || uses (ID::of (t, ID::lowCut)); if (t == 2) inUse[t][2] = inUse[t][2] || uses (ID::drone);
        for (int i = 0; i < 3; ++i) up[(size_t) i] = inUse[t][i] ? 1.0f : 0.0f;
    }
    else if (revealing && ! risen[t])         // each tab the first time it's looked at
    {
        const double now = clock(); if (began[t] < 0 && t == proc.tab) began[t] = now; const auto s = began[t] < 0 ? 0.0f : (float) (now - began[t]);
        const auto slowly = [s] (float from, float to) { const float x = juce::jlimit (0.0f, 1.0f, (s - from) / (to - from)); return x * x * x * (x * (x * 6 - 15) + 10); };
        const float cutsUp = slowly (0, t == 2 ? 2.7f : 3.95f), droneUp = slowly (1.3f, 3.95f);
        for (int i = 0; i < 2; ++i) if (! inUse[t][i]) up[(size_t) i] = cutsUp;
        if (! inUse[t][2]) up[2] = droneUp;
        if (s >= revealTime) { risen[t] = true; up = { 1, 1, 1 }; }
    }
    return up;
}

void ShReverbEditor::lift()
{
    const int t = proc.tab; const auto up = heights (t);
    for (int i = 0; i < 2; ++i) if (auto* c = cuts[t][i]; c->rise != up[(size_t) i] || c->isVisible() != (up[(size_t) i] > 0)) { c->rise = up[(size_t) i]; c->setVisible (c->rise > 0); c->repaint(); }
    if (t == 2) { drone->setVisible (up[2] > 0); drone->setAlpha (markSeen (up[2])); if (rise[2] != up[2]) page.repaint (droneWords()); }
    std::copy (up.begin(), up.end(), rise);
}

// Nothing moves by itself, except once when the secret is found, so this only looks for what was turned, by hand or by the song. After a picture it leaves
// at least as much time free as the picture took.
void ShReverbEditor::timerCallback()
{
    if (resizedAt > 0 && juce::Time::getMillisecondCounterHiRes() - resizedAt > 150) { resizedAt = 0; page.repaint(); }
    if (isShowing() && juce::Time::getMillisecondCounterHiRes() - drawnAt > (isRevealing() ? 25.0f : light.lastWork)) step();
    // The time nobody needs: not while a knob is held, the window is being resized or the secret comes up.
    if (isShowing() && resizedAt == 0 && ! isRevealing() && ! goingBack.on && ! isMouseButtonDownAnywhere()) prepare (8);
}

bool ShReverbEditor::prepare (double milliseconds)
{
    const float scale = light.scaleNow(); if (scale == 0) return false;          // its own picture first
    for (int i = 1; i < 3; ++i) if (const int t = (proc.tab + i) % 3; ! light.ahead (sceneOf (t), scale, milliseconds)) return false;
    return true;
}

Scene ShReverbEditor::sceneOf (int t)
{
    Scene s; s.tab = t; const auto up = heights (t); std::copy (up.begin(), up.end(), s.rise); s.solid = proc.value (ID::of (t, ID::on)) > 0.5f ? 0.68f : 0.0f;
    for (int i = 0; i < Plan::dials (t); ++i) s.dial[i] = (float) dials[t][i]->valueToProportionOfLength (dials[t][i]->getValue());
    return s;
}

void ShReverbEditor::step()
{
    if (stepping) return; const juce::ScopedValueSetter<bool> once (stepping, true);       // the knobs it moves back call it too
    lookForCode(); const int t = proc.tab; if (! tabs[t].front) show (t); lift();

    // The vertical dials are part of the picture. The round knobs only turn their own pointer and number.
    const bool isOn = proc.value (ID::of (t, ID::on)) > 0.5f; const Scene next = sceneOf (t);
    if (! (next == scene)) 
    {
        // Drawn right here, so only what changed has to go to the screen. What the window's scale is only shows once it has been painted.
        const bool alike = scene.solid == next.solid && scene.tab == next.tab; scene = next; ++seen.pictures; const float scale = light.scaleNow(); if (scale == 0 || ! alike) page.repaint();
        else { light.render (scene, scale); drawnAt = juce::Time::getMillisecondCounterHiRes(); seen.work += light.lastWork; for (const auto& c : light.changed) page.repaint (c.expanded (2).getSmallestIntegerContainer()); }
    }

    for (auto& k : rooms[t].all) if (const float dim = isOn ? 1.0f : 0.55f; k->dim != dim) { k->dim = dim; k->repaint(); }        // not setAlpha: that draws every knob into a picture of its own first
    if (isOn != wasOn) { wasOn = isOn; page.repaint(); }
    if (const bool d = drone->getToggleState(); d != droneWas) { droneWas = d; page.repaint(); }
    const auto ink = Plan::ink (scene.tab); for (auto* b : { duckDry.get(), duckReverbs.get() }) if (b->ink != ink) { b->ink = ink; b->repaint(); }
    const auto name = juce::String (proc.presetNamed (t, proc.presetOf (t)).name) + (proc.presetIsChanged (t) ? " *" : ""); if (name != presetBar.shown) { presetBar.shown = name; presetBar.repaint(); }
}

void ShReverbEditor::Page::paint (juce::Graphics& g)
{
    // One dot of the picture for one dot of the screen, up to about 4 million.
    const float real = (float) g.getInternalContext().getPhysicalPixelScaleFactor(), scale = std::min (real, 1.7f);
    // While the window is being resized the picture it had is stretched, and drawn sharp again once it holds still.
    const float drawn = owner.resizedAt > 0 ? owner.light.scaleNow() : scale; auto& light = owner.light; const auto& picture = light.render (owner.scene, drawn);
    g.setImageResamplingQuality (std::abs (drawn - real) < 0.001f ? juce::Graphics::lowResamplingQuality : juce::Graphics::highResamplingQuality);
    const auto fit = juce::AffineTransform::scale ((float) Plan::wide / (float) picture.getWidth(), (float) Plan::high / (float) picture.getHeight()); g.drawImageTransformed (picture, fit);
    const auto needed = g.getClipBounds(); for (const auto& on : light.layers) if (! on.area.isEmpty() && needed.intersects (on.area.toFloat().transformedBy (fit).getSmallestIntegerContainer())) g.drawImageTransformed (on.image, juce::AffineTransform::translation (on.area.getPosition()).followedBy (fit));

    if (needed.getY() < 84) { g.setFont (Look::font (34)); g.setColour (Colours::white); g.drawText (apostrophe ("Sh'Reverb"), Rectangle<float> (40, 18, 320, 54), Justification::centredLeft, false); }
    if (needed.getBottom() > 890)
    {
        static const auto mark = [] { auto p = juce::Drawable::parseSVGPath (AllMyWavs::outline); p.setUsingNonZeroWinding (false); return p; }();
        const float s = 17.0f / 242; g.setColour (Colours::white.withAlpha (0.75f)); g.fillPath (mark, juce::AffineTransform::scale (s).translated (1460 - 2190 * s, 897));
    }
    if (owner.scene.tab == 2) { const float x = Plan::knobX (2, Plan::droneAt), see = (owner.wasOn ? 1.0f : 0.55f) * nameSeen (owner.rise[2]); words (g, "Drone", 21, x, 796, see); words (g, owner.drone->getToggleState() ? "On" : "Off", 17, x, 824, see * 0.92f); }
    for (int i = 0; i < Plan::dials (owner.scene.tab); ++i) { const float x = Plan::dialX (owner.scene.tab, i), y = Plan::dialY (owner.scene.dial[i]); g.setColour (Colours::white.withAlpha (owner.wasOn ? 0.93f : 0.5f)); g.fillRoundedRectangle (x - 15, y - 2.4f, 30, 4.8f, 2.4f); }
    if (! owner.wasOn) words (g, juce::String (ID::roomNames[owner.scene.tab]) + " is off. Click its dot to turn it on.", 19, 700, Plan::sizeY, 0.85f);
}
