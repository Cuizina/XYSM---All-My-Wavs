#include "PluginEditor.h"
#include "BinaryData.h"
#include "Title.h"
#include "Logo.h"

using Align = juce::Justification;

juce::Font Look::font (float height)
{
    static const auto face = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratSemiBold_ttf, BinaryData::MontserratSemiBold_ttfSize);
    return juce::Font (juce::FontOptions (face).withPointHeight (height));
}

static juce::String decibels (float v, bool plus)
{
    const auto text = juce::String (std::abs (v), 1);
    return (v < -0.05f ? juce::String::fromUTF8 ("\xe2\x88\x92") : plus && v > 0.05f ? juce::String ("+") : juce::String()) + text;
}

static juce::Colour rgb (juce::uint32 c) { return juce::Colour (0xff000000 | c); }

// A gradient straight down (or across), with evenly spaced colors.
static juce::ColourGradient fade (Rect r, std::initializer_list<juce::Colour> colours, bool across = false)
{
    juce::ColourGradient g (*colours.begin(), r.getTopLeft(), *(colours.end() - 1), across ? r.getTopRight() : r.getBottomLeft(), false);
    int i = 0; for (auto c : colours) { if (i > 0 && i < (int) colours.size() - 1) g.addColour ((double) i / (double) (colours.size() - 1), c); ++i; }
    return g;
}

// Light around a shape: a few soft rings, each wider and fainter.
static void glow (juce::Graphics& g, Rect r, float corner, juce::Colour c, float reach, float strength)
{
    const int rings = juce::jlimit (3, 8, juce::roundToInt (reach));
    for (int i = rings; i > 0; --i)
    {
        const float by = reach * (float) i / (float) rings;
        g.setColour (c.withAlpha (strength / (float) rings)); g.fillRoundedRectangle (r.expanded (by), corner + by);
    }
}

// A piece of dark glass, brighter along its top and bottom edge.
static void glass (juce::Graphics& g, Rect r, float corner, float light)
{
    g.setColour (juce::Colours::black.withAlpha (0.22f)); g.fillRoundedRectangle (r.expanded (1.5f), corner + 1.5f);
    g.setGradientFill (fade (r, { rgb (0x1c5068), rgb (0x0b364b), rgb (0x082b3e), rgb (0x072a3c), rgb (0x0d4153) })); g.setOpacity (light); g.fillRoundedRectangle (r, corner);
    g.setGradientFill (fade (r, { Look::edge, rgb (0x3b7c92), rgb (0x3b7c92), rgb (0x6cc6d2) })); g.setOpacity (light); g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.1f);
}

void History::add (const Column& c)
{
    auto& s = slices[(size_t) (++newest & 4095)];
    const int a = c.clipFirst ? 1 : 0;          // where Inflate sits in the path
    s.in[0] = c.stage[a];     s.out[0] = c.stage[a + 1];
    s.in[1] = c.beforeClip;   s.out[1] = c.stage[2 - a];
    s.in[2] = c.beforeLimit;  s.out[2] = c.stage[3];
    s.reduction = c.reduction;
}

History::Slice History::group (juce::int64 which, int size) const
{
    Slice most;
    for (juce::int64 n = which * size; n < (which + 1) * size; ++n)
    {
        const auto& s = slices[(size_t) (n & 4095)];
        for (int i = 0; i < 3; ++i) { most.in[i] = std::max (most.in[i], s.in[i]); most.out[i] = std::max (most.out[i], s.out[i]); }
        most.reduction = std::min (most.reduction, s.reduction);
    }
    return most;
}

//==============================================================================
Fader::Fader (Kind k, const juce::String& name) : kind (k)
{
    setLookAndFeel (&*look);
    setName (name); setTitle (name);
    setSliderStyle (k == feel ? LinearHorizontal : LinearVertical);
    setTextBoxStyle (NoTextBox, true, 0, 0);
    setSliderSnapsToMousePosition (false);
    setMouseCursor (k == feel ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
}

// The ceiling tag has to sit on its line, and the graph is drawn in plain amplitude, not decibels.
double Fader::valueToProportionOfLength (double v)
{
    if (kind != ceiling) return Slider::valueToProportionOfLength (v);
    const double low = std::pow (10.0, getMinimum() / 20.0);
    return (std::pow (10.0, v / 20.0) - low) / (1.0 - low);
}
double Fader::proportionOfLengthToValue (double p)
{
    if (kind != ceiling) return Slider::proportionOfLengthToValue (p);
    const double low = std::pow (10.0, getMinimum() / 20.0);
    return 20.0 * std::log10 (low + p * (1.0 - low));
}

bool Fader::hitTest (int, int y) { return kind != ceiling || std::abs ((float) y - getPositionOfValue (getValue())) < 18.0f; }

void Fader::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float at = getPositionOfValue (getValue());
    const float light = lit ? 1.0f : 0.4f;
    if (kind == big || kind == small)
    {
        const float k = kind == big ? 1.0f : 0.4f;
        const auto track = r.withSizeKeepingCentre (14 * k, r.getHeight() - 2);
        g.setColour (rgb (0x092b3d)); g.fillRoundedRectangle (track, 7 * k);
        g.setColour (rgb (0x2a5f75).withAlpha (0.9f)); g.drawRoundedRectangle (track.reduced (0.4f), 7 * k, 0.9f);

        const bool twoWay = getMinimum() < 0 && getMaximum() > 0;       // up or down from the middle
        const auto fill = twoWay ? track.withTop (std::min (at, r.getCentreY())).withBottom (std::max (at, r.getCentreY())) : track.withTop (at);
        if (fill.getHeight() > 1)
        {
            const float round = twoWay ? 0.0f : 7 * k;
            if (kind == big && lit) glow (g, fill, round, Look::mint, 6, 0.10f);
            g.setGradientFill (fade (fill, { rgb (0x8ccbd6), rgb (0x5295af), rgb (0x3f7f9b), rgb (0x5295af), rgb (0x8ccbd6) }, true)); g.setOpacity (light); g.fillRoundedRectangle (fill, round);
            g.setGradientFill ({ Look::mint.withAlpha (0.5f * light), 0, at, Look::mint.withAlpha (0.0f), 0, at + 90 * k, false }); g.fillRoundedRectangle (fill, round);
            g.setColour (Look::edge.withAlpha (0.8f * light)); if (! twoWay) g.drawRoundedRectangle (fill.reduced (0.4f), round, 0.9f);
        }

        const auto cap = Rect (60 * k, 36 * k).withCentre ({ r.getCentreX(), at });
        const float corner = 8 * k;
        for (int n = 4; n > 0; --n) { g.setColour (juce::Colours::black.withAlpha (0.13f)); g.fillRoundedRectangle (cap.translated (0, 2 * k).expanded (k * (float) n), corner + k * (float) n); }
        g.setGradientFill (fade (cap, { rgb (0x4f859b), rgb (0x2d5e76), rgb (0x215468), rgb (0x256a7a), rgb (0x1c6c76), rgb (0x1e8084), lit ? rgb (0x2fb3a8) : rgb (0x24707c) })); g.fillRoundedRectangle (cap, corner);
        if (lit)        // the bar's light coming up through the glass
        {
            juce::Graphics::ScopedSaveState keep (g); juce::Path body; body.addRoundedRectangle (cap, corner); g.reduceClipRegion (body);
            g.setGradientFill ({ Look::mint.withAlpha (0.6f), cap.getCentreX(), cap.getBottom(), Look::mint.withAlpha (0.0f), cap.getCentreX() + 24 * k, cap.getBottom(), true }); g.fillRect (cap);
        }
        g.setGradientFill (fade (cap, { rgb (0x9ccbd8), rgb (0x5f9db0), rgb (0x63b4bd), rgb (0x9af0ea) })); g.drawRoundedRectangle (cap.reduced (0.6f), corner, kind == big ? 1.4f : 1.0f);
        const auto mark = cap.withSizeKeepingCentre (60 * k - (kind == big ? 5.0f : 3.0f), kind == big ? 2.4f : 1.6f);
        g.setColour (Look::edge.withAlpha (0.25f)); g.fillRoundedRectangle (mark.expanded (0, kind == big ? 2.0f : 1.0f), 2);
        g.setColour (Look::bright); g.fillRoundedRectangle (mark, 1);
    }
    else if (kind == ceiling)
    {
        const auto tag = Rect (r.getWidth(), 24).withCentre ({ r.getCentreX(), at });
        glow (g, tag.reduced (2), 6, Look::change, 2, 0.35f);
        g.setGradientFill (fade (tag, { rgb (0xd4faf7), Look::name, rgb (0xcbf8f5) })); g.fillRoundedRectangle (tag, 7);
        g.setColour (Look::ink); g.setFont (Look::font (13.5f)); g.drawText (decibels ((float) getValue(), false), tag, Align::centred, false);
    }
    else
    {
        const auto track = r.withSizeKeepingCentre (r.getWidth(), 7);
        g.setColour (rgb (0x0b3447)); g.fillRoundedRectangle (track, 3.5f);
        g.setGradientFill (fade (track, { rgb (0x5fb0bf), rgb (0x26586d) })); g.setOpacity (light); g.drawRoundedRectangle (track.reduced (0.5f), 3.5f, 1);
        const auto cap = Rect (14, 22).withCentre ({ at, r.getCentreY() });
        if (lit) glow (g, cap, 4, Look::mint, 5, 0.3f);
        g.setGradientFill (lit ? fade (cap, { rgb (0x9fe6e6), rgb (0x6fc9cc), rgb (0x92f5e6) }) : fade (cap, { rgb (0x44778a), rgb (0x2c5c70) })); g.fillRoundedRectangle (cap, 4);
        g.setColour (Look::bright.withAlpha (0.7f * light)); g.drawRoundedRectangle (cap.reduced (0.5f), 4, 1);
    }
}

void FlatLook::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool)
{
    g.setColour (Look::edge.withAlpha (over ? 1.0f : 0.75f));
    for (float i : { 0.15f, 0.42f, 0.69f }) g.drawLine ((float) w * i, (float) h, (float) w, (float) h * i, 1.2f);
}

juce::Slider::SliderLayout FlatLook::getSliderLayout (juce::Slider& s)
{
    const auto r = s.getLocalBounds();
    if (auto* f = dynamic_cast<Fader*> (&s))
        return { f->kind == Fader::feel ? r.reduced (6, 0) : r.reduced (0, f->kind == Fader::big ? 18 : f->kind == Fader::small ? 9 : 12), {} };
    return { r, {} };
}

//==============================================================================
FlatButton::FlatButton (const juce::String& name, Kind k) : juce::Button (name), kind (k)
{
    setClickingTogglesState (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void FlatButton::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    if (kind == headphones)
    {
        const float k = r.getWidth() / 43.0f;
        const auto disc = r.reduced (1.5f * k);
        if (on) { glow (g, disc, disc.getWidth() / 2, Look::mint, 1.5f, 0.3f); g.setGradientFill (fade (disc, { rgb (0x7dffdf), rgb (0x55ebc6) })); g.fillEllipse (disc); }
        else glass (g, disc, disc.getWidth() / 2, 1.0f);
        if (over) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillEllipse (disc); }
        const auto c = r.getCentre(); juce::Path band;
        band.addCentredArc (c.x, c.y + k, 8.5f * k, 8.5f * k, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
        band.lineTo (c.x + 8.5f * k, c.y + 4 * k); band.startNewSubPath (c.x - 8.5f * k, c.y + k); band.lineTo (c.x - 8.5f * k, c.y + 4 * k);
        g.setColour (on ? Look::ink : Look::name); g.strokePath (band, { 2.0f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
        for (float side : { -1.0f, 1.0f }) g.fillRoundedRectangle (Rect (5 * k, 9 * k).withCentre ({ c.x + side * 7.2f * k, c.y + 5 * k }), 2 * k);
        return;
    }
    if (kind == power)
    {
        const bool lively = on && lit;
        const auto disc = r.reduced (1);
        if (lively) for (int i = 3; i > 0; --i) { g.setColour (Look::mint.withAlpha (0.05f)); g.fillEllipse (disc.expanded ((float) i * 0.5f)); }
        g.setGradientFill (lively ? fade (disc, { rgb (0x04313d), rgb (0x03424b), rgb (0x07665f) }) : fade (disc, { rgb (0x062434), rgb (0x072c3c) })); g.fillEllipse (disc);
        if (over) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillEllipse (disc); }
        g.setGradientFill (lively ? fade (disc, { rgb (0x4f9fb2), rgb (0x2a8c98), rgb (0x35dcc6) }) : fade (disc, { rgb (0x2c5a6c), rgb (0x23495a) })); g.drawEllipse (disc, 1.3f);
        juce::Path p; const auto c = r.getCentre();
        p.addCentredArc (c.x, c.y + 0.8f, 8, 8, 0, 0.7f, juce::MathConstants<float>::twoPi - 0.7f, true);
        p.startNewSubPath (c.x, c.y - 9.5f); p.lineTo (c.x, c.y - 0.5f);
        if (lively) for (float wide : { 9.0f, 6.0f }) { g.setColour (Look::mint.withAlpha (0.13f)); g.strokePath (p, { wide, juce::PathStrokeType::curved, juce::PathStrokeType::rounded }); }
        g.setColour (lively ? rgb (0x8afff1) : Look::off);
        g.strokePath (p, { 2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
        return;
    }
    const bool small = getHeight() < 40;
    const auto body = r.reduced (small ? 1.0f : 0.5f);
    const float corner = small ? 9.0f : 13.0f;
    if (on)
    {
        if (lit) glow (g, body, corner, Look::mint, 1.5f, 0.3f);
        g.setGradientFill (fade (body, { rgb (0x7dffdf), rgb (0x55ebc6) })); g.setOpacity (lit ? 1.0f : 0.45f); g.fillRoundedRectangle (body, corner);
    }
    else glass (g, body, corner, lit ? 1.0f : 0.5f);
    if (over) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillRoundedRectangle (body, corner); }
    g.setColour (on ? Look::ink : Look::words.withMultipliedAlpha (lit ? 1.0f : 0.5f)); g.setFont (Look::font (small ? 12.0f : 14.5f)); g.drawText (getButtonText(), r, Align::centred, false);
}

//==============================================================================
namespace
{
    struct Words { const char *name, *unit, *readout, *low, *high, *amount, *feel, *on, *aboutLow, *aboutHigh; };
    const Words words[] = {
        { "Inflate", "AMOUNT", "Added",      "Clean",  "Thick",  ParamIDs::inflate,   ParamIDs::inflateStyle, ParamIDs::inflateOn,
          "Lifts the body of the sound and adds almost no color.", "Adds harmonics as it lifts. Denser and warmer." },
        { "Clip",    "GAIN",   "Shaved off", "Soft",   "Hard",   ParamIDs::clipGain,  ParamIDs::clipStyle,    ParamIDs::clipOn,
          "Rounds peaks off before they reach the line. Warmer.", "Leaves peaks alone until the line, then cuts them flat. Crisper drums." },
        { "Limit",   "GAIN",   "Held back",  "Smooth", "Punchy", ParamIDs::limitGain, ParamIDs::limitStyle,   ParamIDs::limitOn,
          "Never clips. Comes back up slowly after a peak. Clean and even.", "Lets the attack through and shaves the tops. Louder, with more snap." } };
}

static int nameWidth (int stage)
{
    static const std::array<int, 3> wide = [] { std::array<int, 3> w {}; for (int i = 0; i < 3; ++i) w[(size_t) i] = juce::roundToInt (juce::TextLayout::getStringWidth (Look::font (26), words[i].name)); return w; }();
    return wide[(size_t) stage];
}

InfoCard::InfoCard (int s) : stage (s) { setInterceptsMouseClicks (false, false); }

void InfoCard::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setGradientFill (fade (r, { rgb (0x0b3a4e), rgb (0x06283a), rgb (0x07303f) })); g.fillRoundedRectangle (r, 11);
    g.setGradientFill (fade (r, { Look::edge, Look::line, rgb (0x6cc6d2) })); g.drawRoundedRectangle (r.reduced (0.5f), 11, 1.1f);
    juce::AttributedString text; text.setWordWrap (juce::AttributedString::byWord); text.setLineSpacing (3);
    if (stage == oversampling)
    {
        text.append ("Oversampling\n", Look::font (14), Look::name);
        text.append ("Oversampling may result in higher CPU usage.", Look::font (13), Look::words);
    }
    else if (stage == difference)
    {
        text.append ("Hear the difference\n", Look::font (14), Look::name);
        text.append ("Plays only what the plug-in changes, with the volume boost taken out.\n", Look::font (13), Look::words);
        text.append ("\n", Look::font (4), Look::words);
        text.append ("Inflate: the body and harmonics it brings up. Clip and Limit: mostly the peaks they take away.\n", Look::font (13), Look::words);
        text.append ("\n", Look::font (4), Look::words);
        text.append ("It's only for listening. Turn it off to hear your mix again.", Look::font (13), Look::words);
    }
    else
    {
        const auto& w = words[stage];
        text.append (juce::String (w.low) + "\n", Look::font (14), Look::name);
        text.append (juce::String (w.aboutLow) + "\n", Look::font (13), Look::words);
        text.append ("\n", Look::font (4), Look::words);
        text.append (juce::String (w.high) + "\n", Look::font (14), Look::name);
        text.append (w.aboutHigh, Look::font (13), Look::words);
    }
    if (stage == 1)
    {
        text.append ("\n", Look::font (13), Look::words); text.append ("\n", Look::font (4), Look::words);
        text.append ("Protect 808\n", Look::font (14), Look::name);
        text.append ("When the bass goes over the line, turns everything down a little first, so it stays clean.", Look::font (13), Look::words);
    }
    juce::TextLayout layout; layout.createLayout (text, r.getWidth() - 28);
    layout.draw (g, r.withSizeKeepingCentre (r.getWidth() - 28, layout.getHeight()));
}

void InfoMark::paint (juce::Graphics& g)
{
    const bool over = card.isVisible();
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (16, 16);
    g.setColour (over ? Look::change : rgb (0xa9e3ec)); g.drawEllipse (r, 1.4f);
    g.setFont (Look::font (11)); g.drawText ("i", r, Align::centred, false);
}

OversamplingBox::OversamplingBox (MakeLouderProcessor& p) : proc (p), value (p.apvts.getRawParameterValue (ParamIDs::oversampling)) { setTitle ("Oversampling"); refresh(); }
void OversamplingBox::mouseDown (const juce::MouseEvent& e)
{
    const int which = at (e.getPosition()); if (which < 0 || which == shown) return;
    auto* q = proc.apvts.getParameter (ParamIDs::oversampling); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 ((float) which)); q->endChangeGesture(); refresh();
}
void OversamplingBox::paint (juce::Graphics& g)
{
    static const char* const names[] = { "Off", "4x", "8x", "16x" };
    const auto body = getLocalBounds().toFloat().withTrimmedLeft ((float) label).reduced (1.0f); const float wide = body.getWidth() / 4;
    g.setColour (Look::words); g.setFont (Look::font (13)); g.drawText ("Oversampling", 0, 0, label - 12, getHeight(), Align::centredRight, false);
    glass (g, body, 9, 1.0f);
    for (int i = 0; i < 4; ++i)
    {
        const auto r = body.withWidth (wide).translated (wide * (float) i, 0).reduced (2.5f);
        if (i == shown) { g.setGradientFill (fade (r, { rgb (0x7dffdf), rgb (0x55ebc6) })); g.fillRoundedRectangle (r, 6.5f); }
        else if (i == hot) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillRoundedRectangle (r, 6.5f); }
        g.setColour (i == shown ? Look::ink : Look::words); g.setFont (Look::font (12)); g.drawText (names[i], r, Align::centred, false);
    }
}

StageHead::StageHead (StageView& s, const juce::String& name) : power (name + " on", FlatButton::power), stage (s) { addAndMakeVisible (power); }

void StageHead::addPieces (std::vector<Piece>& row)
{
    const int which = stage.which;
    const float x = (float) stage.getX(), w = (float) stage.getWidth(), open = stage.shown.open[which];
    lead = which < 2 ? 26 : 0;
    titleSize = lead + nameWidth (which) + 23;
    // Over the graph's left edge. Inflate, the longest name, starts a little earlier on a narrow panel.
    const float usual = 92.0f + (which < 2 ? 2.0f : 0.0f) - (which == 0 ? juce::jlimit (0.0f, 14.0f, 276.0f - w) : 0.0f);
    const float start = x + usual * juce::jmin (1.0f, w / MakeLouderProcessor::narrowest);
    const float seen = which == 1 ? stage.clear() : 0.0f;
    protect.setAlpha (seen); protect.setVisible (seen > 0.05f);
    const bool over = w < 354;          // with no room left beside the name, it goes over the slider
    kinds.clear();
    auto add = [&] (Kind kind, float at, float size) { kinds.push_back (kind); row.push_back ({ at, size, this }); };
    if (seen > 0.05f && over) add (before, x + 6, 84);
    add (title, start, (float) titleSize + 2);
    if (seen > 0.05f && ! over) add (after, x + w - 156, 104);
    // On the right of the panel, and right beside the name when the graph is away.
    const float beside = start + (float) titleSize + 2, edge = x + w - 44;
    add (button, beside + (edge - beside) * open, 44 + gap * std::max (1 - open, juce::jlimit (0.0f, 1.0f, (w - 270) / 40)));
}

void StageHead::place (const std::vector<Piece>& row)
{
    size_t first = 0; while (first < row.size() && row[first].head != this) ++first;
    if (first + kinds.size() > row.size()) return;
    const int x = juce::roundToInt (row[first].x) - 2;
    auto at = [&] (size_t i) { return juce::roundToInt (row[first + i].x) - x; };
    setBounds (x, top, at (kinds.size() - 1) + 46, 62);
    for (size_t i = 0; i < kinds.size(); ++i)
    {
        if (kinds[i] == title) { if (titleAt != at (i)) { titleAt = at (i); repaint(); } }
        else if (kinds[i] == button) power.setBounds (at (i), 10, 44, 44);
        else protect.setBounds (at (i), 18, kinds[i] == before ? 82 : 100, 28);
    }
}

void StageHead::paint (juce::Graphics& g)
{
    const bool on = stage.isOn();
    if (stage.dragging && stage.proc.folded[stage.which]) { g.setColour (rgb (0x06283b).withAlpha (0.92f)); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (0, 4), 14); }
    const float x = (float) (titleAt + lead);
    if (lead > 0)
    {
        g.setColour (Look::quiet);
        for (float dot : { 26.0f, 18.0f }) for (int y : { 25, 32, 39 }) g.fillEllipse (x - dot, (float) y - 2, 4, 4);
    }
    g.setColour (on ? Look::name : Look::off); g.setFont (Look::font (26)); g.drawText (words[stage.which].name, Rect (x, 10, 190, 44), Align::centredLeft, false);
    juce::Path arrow; arrow.startNewSubPath (-4.6f, -2.3f); arrow.lineTo (0, 2.3f); arrow.lineTo (4.6f, -2.3f);
    g.setColour (hot ? Look::change : on ? Look::quiet : Look::off);
    g.strokePath (arrow, { 1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded }, juce::AffineTransform::translation (x + (float) nameWidth (stage.which) + 13, 34));
}

void StageHead::point (bool over)
{
    if (hot == over) return;
    hot = over; repaint(); setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

float StageHead::way() const
{
    // The other panel is at least as wide as its name. A name on its own doesn't have to cross a whole wide graph.
    const float width = std::max (150.0f, stage.proc.width[1 - stage.which].load());
    return stage.proc.folded[stage.which] ? std::min (360.0f, width) : width;
}

void StageHead::mouseDown (const juce::MouseEvent& e)
{
    pressed = overName (e.getPosition()); moved = false; point (pressed);
    grabbedAt = e.getEventRelativeTo (getParentComponent()).getPosition(); homeThen = getX();
    startThen = stage.which < 2 && stage.slot() == 1 ? way() : 0.0f;
}

void StageHead::mouseDrag (const juce::MouseEvent& e)
{
    if (! pressed) return;
    const auto by = e.getEventRelativeTo (getParentComponent()).getPosition() - grabbedAt;       // on the page, since this moves
    if (! moved)        // a hand that shakes a little is still clicking
    {
        if (by.getDistanceFromOrigin() < 8) return;
        moved = true;
        if (stage.which < 2) { stage.dragging = true; setMouseCursor (juce::MouseCursor::DraggingHandCursor); stage.toFront (false); toFront (false); }
    }
    if (stage.which == 2) return;
    const float all = way(), gone = juce::jlimit (0.0f, all, startThen + (float) by.x);
    stage.setTopLeftPosition (StageView::left + juce::roundToInt (gone * stage.proc.width[1 - stage.which] / all), stage.getY());
    setTopLeftPosition (juce::jlimit (StageView::left, StageView::left + (int) MakeLouderProcessor::panelsWidth - getWidth(), homeThen + (stage.proc.folded[stage.which] ? by.x : juce::roundToInt (gone - startThen))), getY());
    const bool right = gone > all * 0.5f;
    stage.setOrder (stage.which == 0 ? right : ! right);
}

void StageHead::mouseUp (const juce::MouseEvent& e)
{
    if (pressed && ! moved) stage.fold (! stage.proc.folded[stage.which]);
    pressed = false; stage.dragging = false; hot = ! hot; point (overName (e.getPosition())); repaint(); stage.repaint();
}

StageView::StageView (int w, MakeLouderProcessor& p, History& h, Layout& l)
    : which (w), card (w), head (*this, words[w].name), proc (p), history (h), shown (l),
      amount (Fader::big, juce::String (words[w].name) + " " + juce::String (words[w].unit).toLowerCase()),
      feel (Fader::feel, juce::String (words[w].low) + " to " + words[w].high),
      ceiling (Fader::ceiling, juce::String (words[w].name) + " ceiling"),
      info (card),
      powerAttachment (p.apvts, words[w].on, head.power)
{
    addAndMakeVisible (shaft); shaft.setBounds (0, 146, 92, 500); shaft.setInterceptsMouseClicks (false, true);
    shaft.addAndMakeVisible (amount); amount.setBounds (12, 38, 60, 440);
    addAndMakeVisible (feel);
    addAndMakeVisible (info);
    sliders.add (new juce::AudioProcessorValueTreeState::SliderAttachment (p.apvts, words[w].amount, amount));
    sliders.add (new juce::AudioProcessorValueTreeState::SliderAttachment (p.apvts, words[w].feel, feel));
    if (w == 1)
    {
        head.addAndMakeVisible (head.protect);
        protectAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ParamIDs::protect, head.protect);
    }
    if (w > 0)
    {
        sliders.add (new juce::AudioProcessorValueTreeState::SliderAttachment (p.apvts, w == 1 ? ParamIDs::clipCeiling : ParamIDs::limitCeiling, ceiling));
        addAndMakeVisible (ceiling);
    }
    setSize (360, height);
}

void StageView::resized()
{
    const int w = getWidth(), wide = w - 92;
    if (w < 200) return;        // what is placed here is hidden by then
    info.setBounds (w - 22 - extra(), narrow() ? 720 : 726, 24, 24);
    const int before = beside();
    if (narrow()) feel.setBounds (92, 712, wide - 28 - extra(), 40); else feel.setBounds (92 + before, 718, wide - before * 2 - 24 - extra(), 40);
    const int top = juce::roundToInt (floorY - unit) - 12;
    ceiling.setBounds (w - 62, top, 58, juce::roundToInt (unit * (1.0f - dbToGain (-12))) + 24);
}

bool StageView::isOn() const { return value (words[which].on) > 0.5f; }
float StageView::added() const { return isOn() ? std::round ((which == 0 ? reading : value (words[which].amount)) * 10.0f) * 0.1f : 0.0f; }
int StageView::slot() const { return which == 2 ? 2 : (value (ParamIDs::clipFirst) > 0.5f) ? 1 - which : which; }
int StageView::homeX() const { return homeX (slot()); }
int StageView::homeX (int s) const
{
    const int first = value (ParamIDs::clipFirst) > 0.5f ? 1 : 0;
    float x = (float) left;
    if (s > 0) x += shown.width[first];
    if (s > 1) x += shown.width[1 - first];
    if (s > 2) x += shown.width[2];
    return juce::roundToInt (x);
}

// This panel takes `by` more than it had. The others make room: first the space of graphs that are put away, then
// in proportion to what they can spare. What this panel gives back goes to the graphs that are there.
void StageView::widen (float by, const float (&from)[3])
{
    const int a = (which + 1) % 3, b = (which + 2) % 3;
    const float leastA = proc.least (a), leastB = proc.least (b), most = MakeLouderProcessor::panelsWidth - leastA - leastB;
    const float mine = juce::jlimit (proc.least (which), most, from[which] + by), spare = most - mine;
    const float hadA = from[a] - leastA, hadB = from[b] - leastB;
    float forA = hadA + hadB > 1 ? spare * hadA / (hadA + hadB) : spare * 0.5f;
    if (proc.folded[a] != proc.folded[b])
    {
        const bool smaller = mine > from[which];
        const float away = proc.folded[a] ? hadA : hadB, there = proc.folded[a] ? hadB : hadA;
        const float keeps = smaller ? std::min (there, spare) : spare - std::min (away, spare);     // the graph that is there
        forA = proc.folded[a] ? spare - keeps : keeps;
    }
    proc.width[which] = mine; proc.width[a] = leastA + forA; proc.width[b] = leastB + spare - forA;
}

// While graphs are put away, only one side of an edge gives or gets, so the edge stays under the mouse and
// the graph can go under the names. Their space goes first.
void StageView::pull (bool leftSide, float by, const float (&from)[3])
{
    float now[] = { from[0], from[1], from[2] };
    std::vector<int> side;          // the nearest first
    for (int s = slot() + (leftSide ? -1 : 1); s >= 0 && s < 3; s += leftSide ? -1 : 1) side.push_back (at (s));
    std::stable_sort (side.begin(), side.end(), [this] (int a, int b) { return proc.folded[a] && ! proc.folded[b]; });
    if (side.empty()) return;
    if (by > 0)
        for (int i : side) { const float take = juce::jlimit (0.0f, std::max (0.0f, from[i] - proc.least (i)), by); now[i] -= take; now[which] += take; by -= take; }
    else
    {
        const float give = std::min (-by, from[which] - proc.least (which));
        now[side.back()] += give; now[which] -= give;       // a graph that is there, if there is one
    }
    for (int i = 0; i < 3; ++i) proc.width[i] = now[i];
}

void StageView::fold (bool away)
{
    proc.folded[which] = away;
    if (! away && proc.width[which] < MakeLouderProcessor::narrowest)       // its space was taken: back to a third
    {
        const float now[] = { proc.width[0], proc.width[1], proc.width[2] };
        widen (MakeLouderProcessor::panelsWidth / 3 - now[which], now);
    }
}

float StageView::levelY (float level) const { return floorY - unit * level; }

void StageView::refresh (bool readings)
{
    const bool on = isOn();
    if (on != amount.lit) { amount.lit = feel.lit = head.power.lit = head.protect.lit = on; repaint(); head.repaint(); }
    ceiling.setVisible (which > 0 && on && shown.open[which] > 0.99f && getWidth() >= 250);
    amount.setTopLeftPosition (12, 38 + juce::roundToInt ((shown.open[which] - 1) * 528)); amount.setVisible (shown.open[which] > 0);
    const float seen = clear();
    for (juce::Component* c : { (juce::Component*) &feel, (juce::Component*) &info }) { c->setAlpha (seen); c->setVisible (seen > 0.05f); }
    if (readings)
    {
        float most = 0, sum = 0; int counted = 0;
        const auto last = (history.newest + 1) / 4 - 1;
        for (int i = 0; i < 40; ++i)        // the last second
        {
            const auto s = history.group (last - i, 4);
            const float change = which == 2 ? s.reduction : s.out[which] / std::max (1.0e-6f, s.in[which]);
            if (s.in[which] < 0.001f) continue;
            const float db = gainToDb (change);
            most = std::min (most, db); sum += db; ++counted;
        }
        reading = which == 0 ? (counted ? sum / (float) counted : 0.0f) : most;
        repaint (92, 676, getWidth() - 92, 36); repaint (0, 146, 92, 38);
    }
    repaint (graph().toNearestInt().expanded (2));
}

StageView::Part StageView::partAt (juce::Point<int> p) const
{
    if (p.y < 146 || p.y > 674 || proc.folded[which]) return none;
    if (slot() < 2 && p.x >= getWidth() - 8) return rightEdge;
    if (slot() > 0 && p.x >= 85 && p.x < 98) return leftEdge;
    return p.x >= 92 && p.x < 128 && isOn() ? scale : none;
}

void StageView::setHot (Part p)
{
    if (hot == p) return;
    hot = p; repaint();
    setMouseCursor (p == scale ? juce::MouseCursor::UpDownResizeCursor
                    : p == none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::LeftRightResizeCursor);
}

void StageView::mouseMove (const juce::MouseEvent& e) { setHot (partAt (e.getPosition())); }

void StageView::mouseDown (const juce::MouseEvent& e)
{
    grabbed = partAt (e.getPosition()); setHot (grabbed);
    moved = false;
    grabbedAt = e.getEventRelativeTo (getParentComponent()).getPosition().x;       // the panel itself moves
    for (int i = 0; i < 3; ++i) widthsThen[i] = proc.width[i];
    stretchThen = proc.stretch[which];
    repaint();
}

void StageView::mouseDrag (const juce::MouseEvent& e)
{
    if (! moved)        // a hand that shakes a little is still clicking
    {
        if (e.getDistanceFromDragStart() < 3) return;
        moved = true;
    }
    if (grabbed == leftEdge || grabbed == rightEdge)
    {
        const float moved = (float) (e.getEventRelativeTo (getParentComponent()).getPosition().x - grabbedAt);
        if (proc.folded[0] || proc.folded[1] || proc.folded[2]) pull (grabbed == leftEdge, grabbed == leftEdge ? -moved : moved, widthsThen);
        // The middle panel grows to both sides, so either way the edge stays under the mouse.
        else widen ((grabbed == rightEdge ? moved : -moved) * (slot() == 1 ? 2.0f : 1.0f), widthsThen);
        for (int i = 0; i < 3; ++i) shown.width[i] = proc.width[i];       // no gliding under the mouse
    }
    else if (grabbed == scale)
        proc.stretch[which] = juce::jlimit (1.0f, MakeLouderProcessor::longest, stretchThen * std::pow (2.0f, (float) -e.getDistanceFromDragStartY() / 90.0f));
}

void StageView::mouseUp (const juce::MouseEvent& e)
{
    if (! moved && (grabbed == leftEdge || grabbed == rightEdge))       // takes the space of graphs that are put away
    {
        float free = 0; for (int i = 0; i < 3; ++i) if (proc.folded[i]) free += proc.width[i] - proc.least (i);
        if (free > 0) widen (free, widthsThen);
    }
    grabbed = none; setHot (partAt (e.getPosition())); repaint();
}

void StageView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto p = partAt (e.getPosition());
    if (p == scale) proc.stretch[which] = 1;
    if (p == leftEdge || p == rightEdge)        // equal widths. Graphs that are put away get none, so this never undoes the click before it
    {
        float room = MakeLouderProcessor::panelsWidth; int there = 0;
        for (int i = 0; i < 3; ++i) if (proc.folded[i]) room -= proc.least (i); else ++there;
        for (int i = 0; i < 3; ++i) proc.width[i] = proc.folded[i] ? proc.least (i) : room / (float) there;
    }
    grabbed = none;
}

void StageView::setOrder (bool clipFirst)
{
    if ((value (ParamIDs::clipFirst) > 0.5f) == clipFirst) return;
    auto* p = proc.apvts.getParameter (ParamIDs::clipFirst);
    p->beginChangeGesture(); p->setValueNotifyingHost (clipFirst ? 1.0f : 0.0f); p->endChangeGesture();
}

void StageView::paint (juce::Graphics& g)
{
    const auto& w = words[which];
    const auto graph = this->graph();
    const int width = getWidth(), wide = width - 92;
    const bool on = isOn(), diff = value (ParamIDs::difference) > 0.5f;
    const auto ink = on ? Look::words : Look::off;

    if (dragging && ! proc.folded[which]) { g.setColour (rgb (0x06283b).withAlpha (0.92f)); g.fillRoundedRectangle (getLocalBounds().toFloat().withTop (84), 14); }

    if (shown.open[which] < 0.004f) return;
    const float seen = clear();
    g.setColour (Look::quiet.withAlpha (seen)); g.setFont (Look::font (13));
    if (narrow())       // under the slider instead of beside it
    {
        g.setFont (Look::font (12));
        g.drawText (w.low, 92, 746, 70, 18, Align::centredLeft, false); g.drawText (w.high, width - 98 - extra(), 746, 70, 18, Align::centredRight, false);
    }
    else { g.drawText (w.low, 92, 718, 70, 40, Align::centredLeft, false); g.drawText (w.high, width - 96 - extra(), 718, 70, 40, Align::centredRight, false); }
    g.setFont (Look::font (14)); g.drawText (w.readout, 92, 680, wide / 2 + 6, 30, Align::centredLeft, false);
    g.setColour (ink.withAlpha (seen)); g.setFont (Look::font (18)); g.drawText (on ? decibels (reading, true) + " dB" : juce::String ("Off"), width - 90, 680, 90, 30, Align::centredRight, false);

    if (shown.open[which] < 0.996f)     // on its way up, behind the name
    {
        g.reduceClipRegion (0, 146, width, height);
        g.addTransform (juce::AffineTransform::translation (0, (shown.open[which] - 1) * 528));
    }
    g.setColour (Look::words); g.setFont (Look::font (17));
    const float v = value (w.amount);
    g.drawText (which == 0 ? juce::String (juce::roundToInt (v * 100)) + "%" : decibels (v, true) + " dB", -2, 148, 90, 30, Align::centred, false);
    g.setColour (Look::quiet); g.setFont (Look::font (13)); g.drawText (w.unit, 0, 634, 84, 24, Align::centred, false);

    if (width < 130) return;        // on its way in or out
    const bool busy = hot == scale || grabbed == scale; const float stretch = proc.stretch[which], roof = which > 0 ? dbToGain ((float) ceiling.getValue()) : 2.0f;
    const auto above = g.getInternalContext().getPhysicalPixelScaleFactor(); const juce::Point<int> origin (getX(), getY());
    if (quick.place (above, graph + origin.toFloat() + juce::Point<float> (0, (shown.open[which] - 1) * 528), 2, juce::String (on ? 1 : 0) + (busy ? "b" : "") + juce::String ((int) hot) + " " + juce::String (stretch, 1)))
    {
        const auto small = graph.withPosition (0, 0);
        quick.still (quick.under, [&] (juce::Graphics& o) { drawBehind (o, small); });
        quick.still (quick.over, [&] (juce::Graphics& o) { drawInFront (o, small, busy, stretch); });
        Quick::Pixels round; quick.still (round, [&] (juce::Graphics& o) { o.setColour (juce::Colours::white); o.fillRoundedRectangle (small, 13); });
        mask.resize (round.size()); for (size_t i = 0; i < round.size(); ++i) mask[i] = (juce::uint8) (round[i] >> 24);
        shades.clear();
    }
    quick.begin();
    if (on) drawWave (graph, stretch, roof);
    quick.finish (g, { origin.x, origin.y + juce::roundToInt ((shown.open[which] - 1) * 528) }, mask);
}

// As many levels as fit, the round ones first.
int StageView::marksOn (Rect graph, float (&marks)[24]) const
{
    int marked = 0; const float lift = graph.getY() - 150;
    for (float db : { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -3.0f, -9.0f, -1.0f, -2.0f, -4.0f, 1.0f, 3.0f, -5.0f, -7.0f, -8.0f, -10.0f, -15.0f, -30.0f })
    {
        const float at = levelY (dbToGain (db)) + lift; bool clear = at > graph.getY() + 12 && at < floorY + lift - 10;
        for (int i = 0; i < marked; ++i) clear = clear && std::abs (levelY (dbToGain (marks[i])) + lift - at) > 30;
        if (clear) marks[marked++] = db;
    }
    return marked;
}

void StageView::drawBehind (juce::Graphics& g, Rect graph) const
{
    g.setGradientFill (fade (graph, { rgb (0x032d38), rgb (0x011e27), rgb (0x001a21), rgb (0x001a21), rgb (0x001c23) })); g.fillRect (graph.expanded (3));
    if (! isOn()) return;
    float marks[24]; const int marked = marksOn (graph, marks);
    g.setColour (Look::grid); for (int i = 0; i < marked; ++i) g.fillRect (graph.withTrimmedLeft (34).withY (levelY (dbToGain (marks[i])) - 150).withHeight (1));
}

void StageView::drawInFront (juce::Graphics& g, Rect graph, bool busy, float stretch) const
{
    juce::Path box; box.addRoundedRectangle (graph, 13); const bool on = isOn(); const float lift = -150;
    if (on)
    {
        juce::Graphics::ScopedSaveState keep (g); g.reduceClipRegion (box); float marks[24]; const int marked = marksOn (graph, marks);
        // The scale. Dragging it up or down makes the wave longer or shorter.
        g.setColour (Look::well.withAlpha (busy ? 0.8f : 0.45f)); g.fillRect (graph.withWidth (34));
        g.setFont (Look::font (11.5f)); g.setColour (busy ? Look::change : Look::words);
        for (int i = 0; i < marked; ++i) g.drawText (decibels (marks[i], true).upToFirstOccurrenceOf (".", false, false), Rect (graph.getX(), levelY (dbToGain (marks[i])) + lift - 8, 34, 16), Align::centred, false);
        if (busy || stretch > 1.01f)
        {
            const auto tag = Rect (graph.getX() + 40, floorY + lift - 30, 44, 22);
            g.setColour (Look::well.withAlpha (0.85f)); g.fillRoundedRectangle (tag, 6);
            g.setColour (Look::words); g.drawText (juce::String (stretch, 1) + "x", tag, Align::centred, false);
        }
    }
    else { g.setColour (Look::off); g.setFont (Look::font (15)); g.drawText ("Bypassed", graph, Align::centred, false); }
    // Light along the glass: strongest at the bottom, with a soft inner edge.
    if (on)
    {
        g.setGradientFill (fade (graph, { rgb (0x3aa0ac).withAlpha (0.25f), rgb (0x1f7f8c).withAlpha (0.12f), rgb (0x1f7f8c).withAlpha (0.12f), Look::mint.withAlpha (0.28f) }));
        juce::Path inner; inner.addRoundedRectangle (graph.reduced (1.5f), 11); g.strokePath (inner, juce::PathStrokeType (3.0f));
        g.setGradientFill (fade (graph, { rgb (0x6fc0cc), rgb (0x2b7f90), rgb (0x2b7f90), rgb (0x2f93a0), rgb (0x5ff0de) }));
    }
    else g.setColour (rgb (0x1d4657));
    g.strokePath (box, juce::PathStrokeType (1.3f));
    if (hot == leftEdge || hot == rightEdge)
    {
        g.setColour (Look::change);
        g.fillRoundedRectangle (Rect (hot == leftEdge ? graph.getX() - 1 : graph.getRight() - 3, graph.getCentreY() - 40, 4, 80), 2);
    }
}

void StageView::drawWave (Rect graph, float stretch, float roof)
{
    const bool diff = value (ParamIDs::difference) > 0.5f; const float k = quick.k;
    auto Y = [&] (float y) { return quick.top + (y - 150) * k; };        // from the page to the screen's pixels
    // Normally four slices make a point. Stretched, the points get finer, so the wave gains detail.
    const int size = stretch < 1.01f ? 4 : stretch <= 2.0f ? 2 : 1;
    const float step = 0.25f * stretch * (float) size;      // from point to point
    const auto newest = std::min ((history.newest + 1) / size - 1, (juce::int64) (history.position / size) + 1);
    const int count = (int) (graph.getWidth() / step) + 4;
    points.clear(); for (int i = 0; i < count; ++i) points.push_back (history.group (newest - i, size));
    const float start = quick.left + (-1.0f + (float) (history.position / size - (double) newest) * step) * k;
    // The louder of left and right, and of the wave's upward and downward swings.
    enum { incoming, outgoing, cut };
    auto shape = [&] (Quick::Edge& e, int kind)
    { quick.trace (e, start, step * k, count, [&] (int i) { const auto& s = points[(size_t) i]; return Y (levelY (std::min (1.5f, kind == incoming || (kind == cut && s.in[which] > roof) ? s.in[which] : s.out[which]))); }); };
    shape (in, incoming); shape (out, which == 0 ? outgoing : cut);

    const float ceilingLine = levelY (roof);
    if (shades.size() != 5 || shadeRoof != roof)
    {
        shades.resize (5); shadeRoof = roof;
        // Lit from above: the loudest peaks are the brightest, in Clip and Limit right at the line.
        const auto from = which == 0 ? graph : graph.withTop (std::min (ceilingLine, floorY - 1));
        Quick::rows (shades[0], quick.h, Y (from.getY()), from.getHeight() * k, which == 0 ? fade (from, { rgb (0x22f0d6), rgb (0x16e6cc), rgb (0x0cc9b5), rgb (0x028a83), rgb (0x00585c), rgb (0x004f55) })
                                                                                          : fade (from, { rgb (0x14dec6), rgb (0x04b8a8), rgb (0x02958c), rgb (0x016d6b), rgb (0x00575b), rgb (0x004f55) }));
        Quick::rows (shades[1], quick.h, Y (graph.getY()), graph.getHeight() * k, which == 2 ? fade (graph, { rgb (0x7dfbf4), rgb (0x3df3dc), rgb (0x2bd9c4) }) : fade (graph, { rgb (0x1fd9c0), rgb (0x8ffbf2), rgb (0x55ffe8), rgb (0x3dfbe0) }));
        shades[2].assign ((size_t) quick.h, Look::faint.getARGB()); shades[3].assign ((size_t) quick.h, rgb (0x05585b).getARGB()); shades[4].assign ((size_t) quick.h, Look::well.getARGB());
    }
    const auto &body = shades[0], &light = shades[1], &faint = shades[2], &over = shades[3], &well = shades[4];
    const float roofTop = Y (graph.getY()), ground = Y (floorY), line = Y (ceilingLine);
    if (which == 0) { quick.fill (out, light, roofTop, ground); quick.fill (in, diff ? well : body, roofTop, ground); }        // what is added, on top of what came in
    else
    {
        // A peak that goes over the line is drawn as one solid shape, cut by the line. What came out
        // can end a little below it, and drawing that left a dim gap between the two parts.
        if (! diff) { quick.fill (in, faint, line, ground); quick.fill (out, body, line, ground); }
        if (which == 1) quick.fill (out, light, roofTop, line); else quick.fill (in, over, roofTop, line);       // over the line: shaved off by Clip
        quick.line (line - 2 * k, line + 2 * k, Look::edge.withAlpha (0.18f)); quick.line (line - 0.7f * k, line + 0.7f * k, Look::bright);
    }
    if (which == 2)
    {
        quick.trace (held, start, step * k, count, [&] (int i) { return Y (graph.getY() + 1 + (1.0f - points[(size_t) i].reduction) * 130.0f); });
        quick.fill (held, light, roofTop, ground, true);
    }
}

//==============================================================================
GainView::GainView (MakeLouderProcessor& p, const char* id, const juce::String& n)
    : name (n), gain (Fader::small, n + " gain"), attachment (p.apvts, id, gain)
{
    addAndMakeVisible (gain); gain.setBounds (26, 452, 32, 176);
}

void GainView::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale (0.8f, 0.8f, 42, 646));      // GAIN stays level with the big sliders' words
    g.setColour (Look::bright); g.setFont (Look::font (18)); g.drawText (name, 0, 330, 84, 36, Align::centred, false);
    g.setColour (Look::words); g.setFont (Look::font (15)); g.drawText (decibels ((float) gain.getValue(), true) + " dB", -3, 368, 92, 30, Align::centred, false);
    g.setColour (Look::quiet); g.setFont (Look::font (13)); g.drawText ("GAIN", 0, 634, 84, 24, Align::centred, false);
}

//==============================================================================
PresetMenu::PresetMenu (MakeLouderProcessor& p) : proc (p) { setTitle ("Presets"); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

int PresetMenu::rowAt (juce::Point<int> p)
{
    const auto rows = list().reduced (6);
    return rows.contains (p) ? juce::jmin (presetCount - 1, (p.y - rows.getY()) / rowHeight) : -1;
}

void PresetMenu::mouseUp (const juce::MouseEvent& e)
{
    const int row = rowAt (e.getPosition());
    if (row >= 0) proc.usePreset (row);
    if (row >= 0 || ! list().contains (e.getPosition())) setVisible (false);
}

void PresetMenu::paint (juce::Graphics& g)
{
    const auto r = list().toFloat();
    for (int n = 6; n > 0; --n) { g.setColour (juce::Colours::black.withAlpha (0.08f)); g.fillRoundedRectangle (r.translated (0, 3).expanded ((float) n), 12 + (float) n); }
    g.setGradientFill (fade (r, { rgb (0x0b3a4e), rgb (0x06283a), rgb (0x07303f) })); g.fillRoundedRectangle (r, 12);
    g.setGradientFill (fade (r, { Look::edge, Look::line, rgb (0x6cc6d2) })); g.drawRoundedRectangle (r.reduced (0.5f), 12, 1.1f);
    for (int i = 0; i < presetCount; ++i)
    {
        const auto row = r.reduced (6).withHeight ((float) rowHeight).translated (0, (float) (i * rowHeight));
        const bool now = i == proc.preset;
        if (i == hot) { g.setColour (Look::mint.withAlpha (0.16f)); g.fillRoundedRectangle (row, 7); }
        if (now) { g.setColour (Look::mint); g.fillEllipse (Rect (6, 6).withCentre ({ row.getX() + 13, row.getCentreY() })); }
        g.setColour (now || i == hot ? Look::change : Look::name); g.setFont (Look::font (15)); g.drawText (presets[i].name, row.withTrimmedLeft (26), Align::centredLeft, false);
        g.setColour (Look::quiet.withAlpha (0.8f)); g.setFont (Look::font (12.5f)); g.drawText (presets[i].style, row.withTrimmedRight (12), Align::centredRight, false);
    }
}

PresetBox::PresetBox (MakeLouderProcessor& p, PresetMenu& m) : proc (p), menu (m) { setTitle ("Preset"); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

void PresetBox::mouseDown (const juce::MouseEvent& e)
{
    const int now = proc.preset, side = sideAt (e.x);
    if (side == middle) { menu.point (-1); menu.setVisible (true); menu.toFront (false); }
    else proc.usePreset (now < 0 ? (side == next ? 0 : presetCount - 1) : (now + side + presetCount) % presetCount);
    refresh();
}

void PresetBox::refresh()
{
    const int now = proc.preset; const bool moved = proc.presetChanged();
    if (now != shown || moved != changed) { shown = now; changed = moved; repaint(); }
}

void PresetBox::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.5f);
    // Kept quiet, so the title and the panel names come first.
    g.setColour (rgb (0x052234).withAlpha (hot == none ? 0.55f : 0.9f)); g.fillRoundedRectangle (r, 9);
    g.setColour (rgb (0x23495a)); g.drawRoundedRectangle (r.reduced (0.5f), 9, 1.0f);
    for (float side : { -1.0f, 1.0f })
    {
        const float x = r.getCentreX() + side * (r.getWidth() * 0.5f - 18), y = r.getCentreY();
        juce::Path arrow; arrow.startNewSubPath (x - side * 2.3f, y - 4.2f); arrow.lineTo (x + side * 2.3f, y); arrow.lineTo (x - side * 2.3f, y + 4.2f);
        g.setColour (hot == (int) side ? Look::name : Look::off); g.strokePath (arrow, { 1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    }
    g.setColour (hot == middle ? Look::name : rgb (0x93b9c5)); g.setFont (Look::font (14));
    g.drawText (shown < 0 ? juce::String ("Presets") : juce::String (presets[shown].name) + (changed ? " *" : ""), r.reduced (34, 0), Align::centred, false);
}

//==============================================================================
MeterView::MeterView (MakeLouderProcessor& p) : proc (p)
{
    setTitle ("Loudness. Click to start over."); setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

static juce::String loudness (float v) { return v <= Loudness::silence ? juce::String::fromUTF8 ("\xe2\x80\x93") : decibels (v, false); }
static juce::String peakText (float v) { return v > 0.0001f ? decibels (gainToDb (v), true) : loudness (-99); }

// Draws again only what looks different.
void MeterView::refresh()
{
    const auto step = [] (float lufs) { return juce::roundToInt (juce::jlimit (0.0f, 30.0f, -lufs) * 40); };
    const juce::String gain = added < 0.05f ? juce::String ("0.0") : decibels (added, true), recent = loudness (proc.shortTerm), whole = loudness (proc.whole), peak = peakText (proc.peak);
    const int bar = step (proc.momentary), mark = step (proc.whole);
    if (gain != seen[0]) repaint (17, 0, 86, 57);
    if (bar != seenBar || mark != seenMark) repaint (42, 105, 36, 362);
    if (recent != seen[1]) repaint (0, 474, 120, 36);
    if (whole != seen[2]) repaint (58, 538, 46, 18);
    if (peak != seen[3]) repaint (58, 560, 46, 18);
    seen[0] = gain; seen[1] = recent; seen[2] = whole; seen[3] = peak; seenBar = bar; seenMark = mark;
}

void MeterView::paint (juce::Graphics& g)
{
    if (g.clipRegionIntersects ({ 17, 0, 86, 57 }))
    {   // The gain dialled in: Inflate's lift, Clip's gain and Limit's gain.
        const Rect box (18, 0, 84, 56);
        g.setGradientFill (fade (box, { rgb (0x7dffdf), rgb (0x62f6d0), rgb (0x55ebc6) })); g.fillRoundedRectangle (box, 9);
        g.setColour (Look::bright.withAlpha (0.45f)); g.drawRoundedRectangle (box.reduced (0.6f), 9, 1.1f);
        g.setColour (Look::ink); g.setFont (Look::font (22)); g.drawText ((added < 0.05f ? juce::String ("0.0") : decibels (added, true)), box.withHeight (38).translated (0, 1), Align::centred, false);
        g.setFont (Look::font (11.5f)); g.drawText ("dB added", box.withTop (box.getBottom() - 23), Align::centredTop, false);
    }
    g.addTransform (juce::AffineTransform::translation (0, 106));       // the LUFS meter, under the box
    const Rect tube (43, 0, 34, 360);        // on the middle of the box
    auto y = [] (float lufs) { return 8.0f + 344.0f * juce::jlimit (0.0f, 1.0f, -lufs / 30.0f); };
    const float now = proc.momentary, recent = proc.shortTerm, whole = proc.whole, peak = proc.peak;
    juce::Path shape; shape.addRoundedRectangle (tube, 7);
    if (g.clipRegionIntersects ({ 42, -1, 36, 362 }))
    {
        juce::Graphics::ScopedSaveState keep (g); g.reduceClipRegion (shape);
        g.setGradientFill (fade (tube, { rgb (0x0a3246), rgb (0x04202f), rgb (0x02212b) })); g.fillRect (tube);
        if (now > -30)
        {
            const auto bar = tube.withTop (y (now));
            g.setGradientFill (fade (tube, { rgb (0x5cf5de), rgb (0x3ce7d0), rgb (0x22d0c0), rgb (0x1bc4b7) })); g.fillRect (bar);
            g.setGradientFill (fade (tube, { rgb (0x9bfffb), rgb (0x9bfffb).withAlpha (0.12f), rgb (0x9bfffb).withAlpha (0.0f), rgb (0x9bfffb).withAlpha (0.12f), rgb (0x9bfffb) }, true)); g.setOpacity (0.75f); g.fillRect (bar);
        }
        if (whole > -30) { g.setColour (juce::Colours::white); g.fillRect (Rect (tube.getX(), y (whole) - 1.2f, tube.getWidth(), 2.4f)); }
    }
    if (g.clipRegionIntersects ({ 42, -1, 36, 362 })) { g.setGradientFill (fade (tube, { rgb (0x4d92a6), rgb (0x2a6379), rgb (0x4fd6cc) })); g.drawRoundedRectangle (tube.reduced (0.5f), 7, 1.1f); }
    const auto minus = juce::String::fromUTF8 ("\xe2\x88\x92");
    g.setColour (Look::quiet); g.setFont (Look::font (12));
    for (int l : { 0, -6, -9, -14, -20, -30 })
    {
        const float at = juce::jlimit (8.0f, 352.0f, y ((float) l));
        g.fillRect (Rect (82, at - 0.5f, 6, 1)); g.drawText (l == 0 ? juce::String ("0") : minus + juce::String (-l), 92, juce::roundToInt (at) - 8, 28, 16, Align::centredLeft, false);
    }
    auto show = [] (float v) { return v <= Loudness::silence ? juce::String::fromUTF8 ("\xe2\x80\x93") : decibels (v, false); };
    g.setColour (Look::words); g.setFont (Look::font (28)); g.drawText (show (recent), 0, 368, 120, 36, Align::centred, false);
    g.setFont (Look::font (12)); g.drawText (show (whole), 58, 432, 44, 18, Align::centredRight, false);
    g.drawText (peak > 0.0001f ? decibels (gainToDb (peak), true) : show (-99), 58, 454, 44, 18, Align::centredRight, false);
    g.setColour (Look::quiet); g.drawText ("Right now", 0, 404, 120, 16, Align::centred, false);
    g.drawText ("Song", 18, 432, 44, 18, Align::centredLeft, false); g.drawText ("Peak", 18, 454, 44, 18, Align::centredLeft, false);
}

//==============================================================================
void MakeLouderEditor::Backdrop::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    juce::ColourGradient deep (rgb (0x07263c), 0, 0, rgb (0x043042), 0, r.getBottom(), false);
    deep.addColour (0.06, rgb (0x041a2d)); deep.addColour (0.3, rgb (0x031625)); deep.addColour (0.8, rgb (0x031424)); deep.addColour (0.93, rgb (0x031d30));
    g.setGradientFill (deep); g.fillAll();
    auto pool = [&] (juce::Colour c, float x, float y, float reach)      // soft light on the background
    { g.setGradientFill ({ c, x, y, c.withAlpha (0.0f), x + reach, y, true }); g.fillEllipse (x - reach, y - reach, reach * 2, reach * 2); };
    pool (rgb (0x0b4a86).withAlpha (0.16f), 0, 520, 420); pool (rgb (0x0b4a86).withAlpha (0.18f), r.getRight(), 330, 460);
    pool (rgb (0x0b7f8c).withAlpha (0.16f), 300, 860, 330); pool (rgb (0x0b7f8c).withAlpha (0.14f), 760, 870, 330);
    glow (g, { 1186, 169, 84, 56 }, 9, Look::mint, 12, 0.10f);          // around the dB added box
    glow (g, { 1211, 275, 34, 360 }, 7, Look::mint, 12, 0.07f);         // and the meter
    g.setColour (Look::edge.withAlpha (0.10f)); g.drawRect (r, 1.5f);

    g.setColour (Look::name);
    const auto name = juce::Drawable::parseSVGPath (Title::outline);
    g.fillPath (name, juce::AffineTransform::scale (0.053f).translated (20, 15));
    g.setColour (Look::words); g.setFont (Look::font (18)); g.drawText ("LUFS", 1186, 233, 84, 36, Align::centred, false);
    auto mark = juce::Drawable::parseSVGPath (Logo::outline); mark.setUsingNonZeroWinding (false);
    g.setColour (rgb (0x569eac)); g.fillPath (mark, mark.getTransformToScaleToFit (1227, 768, 111, 20, true, juce::Justification::centredRight));     // a little darker than the line around the character sliders
}

MakeLouderEditor::MakeLouderEditor (MakeLouderProcessor& p)
    : AudioProcessorEditor (p), proc (p), input (p, ParamIDs::input, "Input"), output (p, ParamIDs::output, "Output"), inflate (0, p, history, shown), clip (1, p, history, shown), limit (2, p, history, shown), presetMenu (p), presetBox (p, presetMenu), oversampling (p), meter (p),
      listenAttachment (p.apvts, ParamIDs::difference, listen)
{
    setLookAndFeel (&*look);
    addAndMakeVisible (page); page.setSize (designWidth, designHeight);
    setOpaque (true);
    page.addAndMakeVisible (backdrop); backdrop.setBounds (page.getLocalBounds()); backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setCachedComponentImage (new Kept (backdrop)); backdrop.setOpaque (true);
    for (auto* s : { &limit, &clip, &inflate }) page.addAndMakeVisible (s);
    for (auto* s : { &limit, &clip, &inflate }) page.addAndMakeVisible (s->head);
    for (auto* s : { &limit, &clip, &inflate }) page.addChildComponent (s->card);
    page.addAndMakeVisible (input); input.setBounds (-4, 0, 86, 700);
    page.addAndMakeVisible (output); output.setBounds (1290, 0, 86, 700);
    page.addAndMakeVisible (meter); meter.setBounds (1168, 169, 120, 584);
    page.addAndMakeVisible (listen); listen.setBounds (1213, 101, 31, 31);      // in line with the power buttons
    page.addChildComponent (listen.card); listen.card.setBounds (1066, 146, 268, 214);
    page.addAndMakeVisible (presetBox); presetBox.setBounds (575, 28, 220, 29);
    page.addAndMakeVisible (oversampling); const int wide = OversamplingBox::label + 4 * OversamplingBox::each; oversampling.setBounds ((designWidth - wide) / 2, 766, wide, 27);
    page.addChildComponent (oversampling.card); oversampling.card.setBounds ((designWidth - 268) / 2, 682, 268, 76);
    page.addChildComponent (presetMenu); presetMenu.setBounds (page.getLocalBounds());
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) designWidth / designHeight);
    setResizeLimits (822, 480, 2740, 1600);
    setSize (1096, 640);
    step (0);
    startTimerHz (60);
}

MakeLouderEditor::~MakeLouderEditor() { stopTimer(); setLookAndFeel (nullptr); }
void MakeLouderEditor::paint (juce::Graphics& g) { g.fillAll (Look::window); }
void MakeLouderEditor::resized() { page.setTransform (juce::AffineTransform::scale ((float) getWidth() / designWidth)); }

void MakeLouderEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    step (lastTime > 0 ? juce::jlimit (0.0, 0.1, now - lastTime) : 0.0);
    lastTime = now;
}

// The heads go where their panels are. Where two would meet, they move apart.
void MakeLouderEditor::placeHeads()
{
    std::vector<StageHead::Piece> row;
    for (int slot = 0; slot < 3; ++slot) for (auto* s : { &inflate, &clip, &limit }) if (s->slot() == slot && ! s->dragging) s->head.addPieces (row);
    float free = (float) StageView::left + 4;
    for (auto& p : row) { p.x = std::max (p.x, free); free = p.x + p.size; }
    free = (float) StageView::left + MakeLouderProcessor::panelsWidth + StageHead::gap;
    for (auto p = row.rbegin(); p != row.rend(); ++p) { p->x = std::min (p->x, free - p->size); free = p->x; }
    for (auto* s : { &inflate, &clip, &limit }) if (! s->dragging) s->head.place (row);
}

void MakeLouderEditor::step (double seconds)
{
    proc.readColumns ([this] (const Column& c)
    { history.add (c); });
    // Slices arrive in lumps. Moving at an even pace a little behind them keeps the drift smooth.
    const double gap = ((double) history.newest - history.position) / Engine::columnsPerSecond;       // in seconds
    if (gap > 1 || seconds <= 0) history.position = (double) history.newest;
    else history.position = std::min ((double) history.newest, history.position + seconds * Engine::columnsPerSecond * (1.0 + 6.0 * (gap - 0.075)));

    sinceReading += seconds;
    const bool readings = sinceReading > 0.4 || seconds <= 0;
    if (readings) sinceReading = 0;
    const float glide = seconds > 0 ? 1.0f - (float) std::exp (-seconds * 13.0) : 1.0f;
    float farthest = 0;
    for (int i = 0; i < 3; ++i)
    {
        const float open = proc.folded[i] ? 0.0f : 1.0f;
        shown.open[i] += (open - shown.open[i]) * glide; if (std::abs (open - shown.open[i]) < 0.003f) shown.open[i] = open;
        shown.width[i] += (proc.width[i] - shown.width[i]) * glide; farthest = std::max (farthest, std::abs (proc.width[i] - shown.width[i]));
    }
    if (farthest < 0.4f) for (int i = 0; i < 3; ++i) shown.width[i] = proc.width[i];
    for (auto* s : { &inflate, &clip, &limit })
    {
        if (shown.open[s->which] > 0 && shown.open[s->which] < 1) s->repaint();
        s->setBounds (s->dragging ? s->getX() : s->homeX(), 0, s->homeWidth(), StageView::height);
        const int tall = s->which == 1 ? 248 : 158;
        s->card.setBounds (juce::jlimit (36, designWidth - 36 - 268, s->getX() + 92 + (std::min (s->getWidth(), 360) - 92 - 268) / 2), 714 - tall, 268, tall);
        s->refresh (readings);
    }
    placeHeads();
    for (auto* v : { &input, &output }) if (readings || v->gain.isMouseButtonDown()) v->repaint();
    presetBox.refresh(); oversampling.refresh();
    meter.added = inflate.added() + clip.added() + limit.added();
    meter.refresh();
}
