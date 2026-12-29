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
}

void Knob::place (float x, float y) { const float side = radius > 90 ? 160.0f : 75.0f, below = radius > 90 ? 130.0f : 78.0f; setBounds (Rectangle<float> (x - side, y - radius - 4, 2 * side, 2 * radius + below).toNearestInt()); }
bool Knob::hitTest (int x, int y) { const float cx = (float) getWidth() / 2, cy = radius + 4; return std::hypot ((float) x - cx, (float) y - cy) < radius + 4 || (std::abs ((float) x - cx) < radius && (float) y > cy); }

void Knob::paint (juce::Graphics& g)
{
    const bool large = radius > 90; const float x = (float) getWidth() / 2, y = radius + 4, a = juce::degreesToRadians (-135.0f + 270.0f * (float) valueToProportionOfLength (getValue())), s = std::sin (a), c = -std::cos (a), see = isEnabled() ? 1.0f : 0.45f;
    juce::Path pointer; pointer.startNewSubPath (x + s * radius * 0.52f, y + c * radius * 0.52f); pointer.lineTo (x + s * radius * 0.8f, y + c * radius * 0.8f);
    g.setColour (Colours::white.withAlpha (0.93f)); g.strokePath (pointer, juce::PathStrokeType (large ? 8.0f : 5.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float name = y + radius + (large ? 38.0f : 30.0f), value = name + (large ? 36.0f : 28.0f);
    words (g, getName(), large ? 27.0f : 21.0f, x, name, see); words (g, getTextFromValue (getValue()), large ? 22.0f : 17.0f, x, value, see * 0.92f);
    if (dot >= 0) lamp (g, x + juce::GlyphArrangement::getStringWidth (Look::font (21), getName()) / 2 + 14, name, 5, 1.5f, dot, see);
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
void ShReverbEditor::PresetBar::move (int by) { const int t = owner.proc.tab; owner.proc.choosePreset (t, (owner.proc.presetOf (t) + by + presetCount) % presetCount); }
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
    const char* sizes[] = { "How long the reverb lasts, from 0.1 to 1.2 seconds. The shadow gets longer with it.", "How long the reverb lasts, from 0.6 to 6 seconds. The shadow gets longer with it.", "How long the reverb lasts, from 2 to 20 seconds. The shadow gets longer with it." };
    for (int i = 0; i < 3; ++i)
    {
        auto& t = tabs[i]; t.name = ID::roomNames[i]; t.setTitle (t.name); t.setTooltip (what[i]); t.setMouseCursor (juce::MouseCursor::PointingHandCursor); t.pick = [this, i] { show (i); }; page.addAndMakeVisible (t); t.setBounds ((int) (Plan::tabX (i) - Plan::tabHalf), 28, 2 * (int) Plan::tabHalf, 56);
        on[i] = std::make_unique<Switch> (Switch::dot, juce::String (ID::roomNames[i]) + " On", juce::String ("Turns ") + ID::roomNames[i] + " on or off. All three can play at once."); page.addAndMakeVisible (*on[i]); on[i]->setBounds ((int) Plan::tabX (i) - 65, 40, 32, 32);
        clicks.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, ID::of (i, ID::on), *on[i]));

        add (i, ID::of (i, ID::size), "Size", sizes[i], Plan::sizeR).place (Plan::sizeX, Plan::sizeY);
        std::vector<Knob*> row;
        if (i == 2) row.push_back (&add (i, ID::sheen, "Sheen", "How much of the reverb climbs an octave higher, over and over. That's the glow in the shadow."));
        row.push_back (&add (i, ID::of (i, ID::color), "Color", "Warm is darker and fuller. Cold is brighter and thinner."));
        row.push_back (ducks[i] = &add (i, ID::of (i, ID::duck), i == 2 ? "Duck" : "Duck Dry", i == 2 ? "Turns this reverb down while the dry sound or the other reverbs are playing, and lets it back up in the gaps. Pick which below." : "Turns this reverb down while the dry sound is playing, and lets it back up in the gaps."));
        ducks[i]->dot = 0;
        row.push_back (&add (i, ID::of (i, ID::move), "Move", "How much the reverb drifts and swirls."));
        if (i == 2) row.push_back (nullptr);
        row.push_back (&add (i, ID::of (i, ID::presence), "Presence", i == 0 ? "Brings the reverb closer: evens it out, a little more clarity, a little less mud, and stronger first bounces." : "Brings the reverb closer: evens it out, a little more clarity and a little less mud."));
        row.push_back (&add (i, ID::of (i, ID::mix), "Mix", "How loud this reverb is. Your dry sound stays the same."));
        for (int n = 0; n < (int) row.size(); ++n) if (row[(size_t) n] != nullptr) row[(size_t) n]->place (Plan::knobX (i, n), Plan::rowY);
    }

    const auto button = [this] (std::unique_ptr<Switch>& b, Switch::Kind k, const char* id, const char* name, const char* hint, Rectangle<int> at) { b = std::make_unique<Switch> (k, name, hint); page.addAndMakeVisible (*b); b->setBounds (at); clicks.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, *b)); };
    const int dx = juce::roundToInt (Plan::knobX (2, Plan::droneAt)), cx = juce::roundToInt (Plan::knobX (2, 2));
    button (dry, Switch::pill, ID::dry, "Dry", "Your sound without reverb. Turn it off when the plug-in is on a send.", { 878, 38, 96, 36 });
    button (sidechain, Switch::pill, ID::sidechain, "Sidechain", "Duck listens to another track instead of the dry sound, on all three tabs. Pick the track in your music app: the Side Chain menu at the top right in Logic, or Sidechain on the plug-in in Ableton.", { 1310, 38, 150, 36 });
    button (drone, Switch::big, ID::drone, "Drone", "Holds the sound that's ringing right now until you click it again.", { dx - 42, (int) Plan::rowY - 42, 84, 84 });
    button (duckDry, Switch::chip, ID::duckDry, "Dry", "Sheen gets out of the way of the dry sound.", { cx - 76, 846, 54, 32 });
    button (duckReverbs, Switch::chip, ID::duckReverbs, "Reverbs", "Sheen gets out of the way of Shadow and Shade.", { cx - 16, 846, 92, 32 });

    page.addAndMakeVisible (presetBar); presetBar.setBounds (1010, 34, 264, 44); presetBar.setMouseCursor (juce::MouseCursor::PointingHandCursor); presetBar.setTitle ("Presets"); presetBar.setTooltip ("Presets for this tab only. The arrows step through them, the name opens the list.");
    hints = std::make_unique<juce::TooltipWindow> (this, 700); hints->setLookAndFeel (&look);

    show (proc.tab); step (0, true);
    setResizable (true, true); if (auto* c = getConstrainer()) { c->setFixedAspectRatio ((double) Plan::wide / Plan::high); c->setSizeLimits (narrowest, narrowest * Plan::high / Plan::wide, widest, widest * Plan::high / Plan::wide); }
    setSize (usual, usual * Plan::high / Plan::wide);
    frames = std::make_unique<juce::VBlankAttachment> (this, [this] { const double now = juce::Time::getMillisecondCounterHiRes(); const auto passed = (float) (last > 0 ? juce::jlimit (0.0, 0.1, (now - last) / 1000) : 0.016); last = now; step (passed); });
}

ShReverbEditor::~ShReverbEditor() { frames = nullptr; hints = nullptr; turns.clear(); clicks.clear(); setLookAndFeel (nullptr); }

Knob& ShReverbEditor::add (int room, const juce::String& id, const juce::String& name, const juce::String& hint, float radius)
{
    auto k = std::make_unique<Knob> (name, hint, radius); auto& r = *k; page.addChildComponent (r);
    turns.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, r));
    auto* p = proc.apvts.getParameter (id); r.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    rooms[room].all.push_back (std::move (k)); return r;
}

void ShReverbEditor::resized() { page.setTransform (juce::AffineTransform::scale ((float) getWidth() / Plan::wide)); }

void ShReverbEditor::show (int t)
{
    proc.tab = t;
    for (int i = 0; i < 3; ++i) { tabs[i].front = i == t; tabs[i].repaint(); for (auto& k : rooms[i].all) k->setVisible (i == t); }
    for (auto* b : { drone.get(), duckDry.get(), duckReverbs.get() }) if (b != nullptr) b->setVisible (t == 2);
}

void ShReverbEditor::step (float seconds, bool settle)
{
    const int t = proc.tab; if (! tabs[t].front) show (t);
    const auto glide = [&] (float& v, float to, float time) { v = settle || std::abs (to - v) < 0.002f ? to : v + (to - v) * (1 - std::exp (-seconds / time)); };
    const auto get = [&] (const char* what) { return proc.value (ID::of (t, what)); };

    // It moves while there's sound, or while you're pointing at it, and comes to rest after that.
    const bool holding = t == 2 && proc.value (ID::drone) > 0.5f, stirring = ! holding && (proc.loudness > 1e-4f || isMouseOver (true));
    glide (awake, stirring ? 1.0f : 0.0f, stirring ? 0.3f : 0.7f); if (awake > 0.003f) phase += seconds * awake;
    glide (lit[t], get (ID::on) > 0.5f ? 1.0f : 0.0f, 0.08f);
    for (int i = 0; i < 3; ++i) { const float goal = proc.engine.ducked[i]; glide (held[i], goal, goal > held[i] ? 0.02f : 0.06f); }

    const float move = get (ID::move); auto next = scene;
    next.tab = t; next.seconds = get (ID::size); next.color = Plan::tint (t, get (ID::color)); next.sway = 0.8f * move * std::sin (phase * 1.9f); next.time = move > 0 ? phase : 0; next.stir = move;
    next.solid = std::pow (get (ID::mix), 0.45f) * 0.98f * (1 - 0.96f * get (ID::duck) * held[t]) * lit[t]; next.glow = t == 2 ? std::pow (proc.value (ID::sheen), 0.7f) : 0;

    // Knobs answer right away; plain swaying is slow enough for 30 pictures a second, and leaves for 20.
    since += seconds; const bool turned = next.tab != scene.tab || next.seconds != scene.seconds || next.color != scene.color || next.glow != scene.glow || next.stir != scene.stir;
    if (settle || turned || since > (t == 1 ? 0.048f : 0.03f)) { since = 0; if (! (next == scene)) { scene = next; if (turned || settle || scale <= 0) page.repaint(); else { light.render (scene, scale); page.repaint (light.changed.getSmallestIntegerContainer()); } } }

    const bool isOn = get (ID::on) > 0.5f; if (isOn != rooms[t].all[0]->isEnabled() || settle) for (auto& k : rooms[t].all) k->setAlpha (isOn ? 1.0f : 0.55f);
    if (const bool d = drone->getToggleState(); d != droneWas) { droneWas = d; page.repaint(); }
    if (isOn != wasOn) { wasOn = isOn; page.repaint(); }
    // Say what Duck listens to.
    const bool other = proc.value (ID::sidechain) > 0.5f; for (int i = 0; i < 3; ++i) if (const juce::String name (i == 2 ? "Duck" : other ? "Duck Side" : "Duck Dry"); ducks[i]->getName() != name) { ducks[i]->setName (name); ducks[i]->repaint(); }
    if (const juce::String name (other ? "Side" : "Dry"); duckDry->getName() != name) { duckDry->setName (name); duckDry->repaint(); }
    const float seen = std::round (held[t] * 20) / 20; if (ducks[t]->dot != seen) { ducks[t]->dot = seen; ducks[t]->repaint(); }
    const auto ink = Plan::ink (scene.color); for (auto* b : { duckDry.get(), duckReverbs.get() }) if (b->ink != ink) { b->ink = ink; b->repaint(); }
    const auto name = juce::String (presets[t][(size_t) proc.presetOf (t)].name) + (proc.presetIsChanged (t) ? " *" : ""); if (name != presetBar.shown) { presetBar.shown = name; presetBar.repaint(); }
}

void ShReverbEditor::Page::paint (juce::Graphics& g)
{
    // One dot of the picture for one dot of the screen, up to about 4 million.
    const float real = (float) g.getInternalContext().getPhysicalPixelScaleFactor(), scale = owner.scale = std::min (real, 1.7f);
    const auto& picture = owner.light.render (owner.scene, scale);
    g.setImageResamplingQuality (std::abs (scale - real) < 0.001f ? juce::Graphics::lowResamplingQuality : juce::Graphics::highResamplingQuality);
    g.drawImageTransformed (picture, juce::AffineTransform::scale ((float) Plan::wide / (float) picture.getWidth(), (float) Plan::high / (float) picture.getHeight()));

    g.setFont (Look::font (34)); g.setColour (Colours::white); g.drawText (apostrophe ("Sh'Reverb"), Rectangle<float> (40, 18, 320, 54), Justification::centredLeft, false);
    static const auto mark = [] { auto p = juce::Drawable::parseSVGPath (AllMyWavs::outline); p.setUsingNonZeroWinding (false); return p; }();
    const float s = 17.0f / 242; g.setColour (Colours::white.withAlpha (0.75f)); g.fillPath (mark, juce::AffineTransform::scale (s).translated (1460 - 2190 * s, 897));
    if (owner.scene.tab == 2) { const float x = Plan::knobX (2, Plan::droneAt), see = owner.wasOn ? 1.0f : 0.55f; words (g, "Drone", 21, x, 796, see); words (g, owner.drone->getToggleState() ? "On" : "Off", 17, x, 824, see * 0.92f); }
    if (! owner.wasOn) words (g, juce::String (ID::roomNames[owner.scene.tab]) + " is off. Click its dot to turn it on.", 19, 900, Plan::sizeY, 0.85f);
}
