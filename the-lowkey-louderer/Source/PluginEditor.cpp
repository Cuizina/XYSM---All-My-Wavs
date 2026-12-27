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
    slices[(size_t) (++newest & 4095)] = { c.lifted, c.limited, c.reduction };
    lifts[(size_t) (newest % (juce::int64) lifts.size())] = c.lift;
}

History::Slice History::group (juce::int64 which, int size) const
{
    Slice most;
    for (juce::int64 n = which * size; n < (which + 1) * size; ++n)
    {
        const auto& s = slices[(size_t) (n & 4095)];
        most.lifted = std::max (most.lifted, s.lifted); most.limited = std::max (most.limited, s.limited); most.reduction = std::min (most.reduction, s.reduction);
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
}

//==============================================================================
static const char* const names[] = { "Lift", "Limit" };
static const char* const switches[] = { ParamIDs::liftOn, ParamIDs::limitOn };

static int textWidth (const juce::String& text, float height) { return juce::roundToInt (juce::TextLayout::getStringWidth (Look::font (height), text)); }

InfoCard::InfoCard (int w) : which (w) { setInterceptsMouseClicks (false, false); }

void InfoCard::paint (juce::Graphics& g)
{
    static const std::vector<std::pair<const char*, const char*>> cards[] = {
        { { "Lift", "Makes the quiet parts louder: tails, body and small details. The slider sets how much the quietest ones get." },
          { "Loud parts", "Stay where they are, so hits keep their punch. Near silence stays down too, and so does the hiss." } },
        { { "Soft", "Starts easing in just before the line and lets go slowly." },
          { "Hard", "Waits for the line and lets go quicker. Tighter." },
          { "Never clips", "Wherever the slider is, it only turns the level down." } },
        { { "Hear the difference", "Plays only what the plug-in adds: the quiet parts it brings up, and any peaks Limit takes away." },
          { nullptr, "It's only for listening. Turn it off to hear your mix again." } } };

    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setGradientFill (fade (r, { rgb (0x0b3a4e), rgb (0x06283a), rgb (0x07303f) })); g.fillRoundedRectangle (r, 11);
    g.setGradientFill (fade (r, { Look::edge, Look::line, rgb (0x6cc6d2) })); g.drawRoundedRectangle (r.reduced (0.5f), 11, 1.1f);
    juce::AttributedString text; text.setWordWrap (juce::AttributedString::byWord); text.setLineSpacing (3);
    bool first = true;
    for (const auto& [title, about] : cards[which])
    {
        if (! first) { text.append ("\n", Look::font (13), Look::words); text.append ("\n", Look::font (4), Look::words); }
        if (title != nullptr) text.append (juce::String (title) + "\n", Look::font (14), Look::name);
        text.append (about, Look::font (13), Look::words); first = false;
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

//==============================================================================
StageHead::StageHead (StageView& s) : power (juce::String (names[s.which]) + " on", FlatButton::power), stage (s), titleSize (textWidth (names[s.which], 26) + 25) { addAndMakeVisible (power); }

void StageHead::place (int x, int width)
{
    setBounds (x, top, std::max (width, least()), 62);
    power.setBounds (getWidth() - 45, 10, 44, 44);
}

void StageHead::paint (juce::Graphics& g)
{
    const bool on = stage.isOn();
    g.setColour (on ? Look::name : Look::off); g.setFont (Look::font (26)); g.drawText (names[stage.which], 0, 10, 190, 44, Align::centredLeft, false);
    juce::Path arrow; arrow.startNewSubPath (-4.6f, -2.3f); arrow.lineTo (0, 2.3f); arrow.lineTo (4.6f, -2.3f);
    g.setColour (hot ? Look::change : on ? Look::quiet : Look::off);
    g.strokePath (arrow, { 1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded }, juce::AffineTransform::translation ((float) titleSize - 12, 34));
}

void StageHead::point (bool over)
{
    if (hot == over) return;
    hot = over; repaint(); setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void StageHead::mouseUp (const juce::MouseEvent& e)
{
    if (overName (e.getPosition()) && overName (e.getMouseDownPosition())) stage.fold (! stage.proc.folded[stage.which]);
}

StageView::StageView (int w, LowkeyProcessor& p, History& h, Layout& l)
    : which (w), inset (w == 0 ? 92 : 28), card (w), head (*this), proc (p), history (h), shown (l), info (card),
      powerAttachment (p.apvts, switches[w], head.power)
{
    auto add = [&] (std::unique_ptr<Fader>& fader, juce::Component& parent, Fader::Kind kind, const char* id, const char* name)
    {
        fader = std::make_unique<Fader> (kind, name); parent.addAndMakeVisible (*fader);
        sliders.add (new juce::AudioProcessorValueTreeState::SliderAttachment (p.apvts, id, *fader));
    };
    if (w == 0)
    {
        addAndMakeVisible (shaft); shaft.setBounds (0, 146, 92, 500); shaft.setInterceptsMouseClicks (false, true);
        add (amount, shaft, Fader::big, ParamIDs::lift, "Lift amount"); amount->setBounds (12, 38, 60, 440);
    }
    else
    {
        add (feel, *this, Fader::feel, ParamIDs::hard, "Soft to Hard");
        add (ceiling, *this, Fader::ceiling, ParamIDs::ceiling, "Limit ceiling");
    }
    addAndMakeVisible (info);
    setSize ((int) LowkeyProcessor::usual[w], height);
}

void StageView::resized()
{
    const int w = getWidth(), right = w - extra();
    if (graph().getWidth() < 170) return;        // what is placed here is hidden by then
    if (which == 0) { info.setBounds (inset + textWidth ("Quiet parts", 14) + 5, 683, 24, 24); return; }
    info.setBounds (right - 22, 726, 24, 24);
    feel->setBounds (inset + 42, 718, right - inset - 42 - 74, 40);
    ceiling->setBounds (w - 62, juce::roundToInt (floorY - unit) - 12, 58, juce::roundToInt (unit * (1.0f - dbToGain (-12))) + 24);
}

bool StageView::isOn() const { return value (switches[which]) > 0.5f; }

// This panel gets `to`, the other one what is left.
void StageView::widen (float to)
{
    const float all = LowkeyProcessor::panelsWidth, mine = juce::jlimit (proc.least (which), all - proc.least (1 - which), to);
    proc.width[which] = mine; proc.width[1 - which] = all - mine;
}

void StageView::fold (bool away)
{
    proc.folded[which] = away;
    if (! away && proc.width[which] < LowkeyProcessor::narrowest)       // its space was taken: back to the usual
    {
        if (proc.folded[1 - which]) widen (LowkeyProcessor::panelsWidth); else widen (LowkeyProcessor::usual[which]);
    }
}

void StageView::refresh (bool readings)
{
    const bool on = isOn();
    if (amount) { if (amount->lit != on) repaint(); amount->lit = on; amount->setTopLeftPosition (12, 38 + juce::roundToInt ((shown.open[which] - 1) * 528)); amount->setVisible (shown.open[which] > 0); }
    if (feel) { if (feel->lit != on) repaint(); feel->lit = on; }
    if (head.power.lit != on) { head.power.lit = on; head.repaint(); }
    if (ceiling) ceiling->setVisible (on && shown.open[which] > 0.99f && graph().getWidth() >= 170);
    const float seen = clear();
    for (juce::Component* c : { (juce::Component*) feel.get(), (juce::Component*) &info }) if (c != nullptr) { c->setAlpha (seen); c->setVisible (seen > 0.05f); }
    if (readings)
    {
        reading = 0;
        if (which == 0) for (float l : history.lifts) reading = std::max (reading, l);
        else
        {
            const auto last = (history.newest + 1) / 4 - 1;
            float least = 1; for (int i = 0; i < 40; ++i) least = std::min (least, history.group (last - i, 4).reduction);        // the last second
            reading = gainToDb (least);
        }
        repaint (inset, 676, getWidth() - inset, 36); if (which == 0) repaint (0, 146, 92, 38);
    }
    repaint (graph().toNearestInt().expanded (2));
}

StageView::Part StageView::partAt (juce::Point<int> p) const
{
    if (p.y < 146 || p.y > 674 || proc.folded[which]) return none;
    if (which == 0 ? p.x >= getWidth() - 8 : p.x >= inset - 8 && p.x < inset + 6) return edge;
    return p.x >= inset && p.x < inset + 36 && isOn() ? scale : none;
}

void StageView::setHot (Part p)
{
    if (hot == p) return;
    hot = p; repaint();
    setMouseCursor (p == scale ? juce::MouseCursor::UpDownResizeCursor
                    : p == none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::LeftRightResizeCursor);
}

void StageView::mouseDown (const juce::MouseEvent& e)
{
    grabbed = partAt (e.getPosition()); setHot (grabbed);
    moved = false;
    grabbedAt = e.getEventRelativeTo (getParentComponent()).getPosition().x;       // the panel itself moves
    widthThen = proc.width[which]; stretchThen = proc.stretch[which];
    repaint();
}

void StageView::mouseDrag (const juce::MouseEvent& e)
{
    if (! moved)        // a hand that shakes a little is still clicking
    {
        if (e.getDistanceFromDragStart() < 3) return;
        moved = true;
    }
    if (grabbed == edge)
    {
        const int by = e.getEventRelativeTo (getParentComponent()).getPosition().x - grabbedAt;
        widen (widthThen + (float) (which == 0 ? by : -by));
        for (int i = 0; i < 2; ++i) shown.width[i] = proc.width[i];       // no gliding under the mouse
    }
    else if (grabbed == scale)
        proc.stretch[which] = juce::jlimit (1.0f, LowkeyProcessor::longest, stretchThen * std::pow (2.0f, (float) -e.getDistanceFromDragStartY() / 90.0f));
}

void StageView::mouseUp (const juce::MouseEvent& e)
{
    if (! moved && grabbed == edge && proc.folded[1 - which]) widen (LowkeyProcessor::panelsWidth);       // takes the space of the graph that is put away
    grabbed = none; setHot (partAt (e.getPosition())); repaint();
}

void StageView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto p = partAt (e.getPosition());
    if (p == scale) proc.stretch[which] = 1;
    if (p == edge && ! proc.folded[1 - which]) widen (LowkeyProcessor::usual[which]);
    grabbed = none;
}

void StageView::paint (juce::Graphics& g)
{
    const auto graph = this->graph();
    const int width = getWidth();
    const bool on = isOn();
    const auto ink = on ? Look::words : Look::off;

    if (shown.open[which] < 0.004f) return;
    const float seen = clear();
    g.setColour (Look::quiet.withAlpha (seen));
    if (which == 1)
    {
        g.setFont (Look::font (13));
        g.drawText ("Soft", inset, 718, 70, 40, Align::centredLeft, false); g.drawText ("Hard", width - 100 - extra(), 718, 70, 40, Align::centredRight, false);
    }
    g.setFont (Look::font (14)); g.drawText (which == 0 ? "Quiet parts" : "Held back", inset, 680, 150, 30, Align::centredLeft, false);
    g.setColour (ink.withAlpha (seen)); g.setFont (Look::font (18)); g.drawText (on ? decibels (reading, true) + " dB" : juce::String ("Off"), width - 90, 680, 90, 30, Align::centredRight, false);

    if (shown.open[which] < 0.996f)     // on its way up, behind the name
    {
        g.reduceClipRegion (0, 146, width, height);
        g.addTransform (juce::AffineTransform::translation (0, (shown.open[which] - 1) * 528));
    }
    if (which == 0)
    {
        g.setColour (Look::words); g.setFont (Look::font (17)); g.drawText (decibels (value (ParamIDs::lift), true) + " dB", -2, 148, 90, 30, Align::centred, false);
        g.setColour (Look::quiet); g.setFont (Look::font (13)); g.drawText ("AMOUNT", 0, 634, 84, 24, Align::centred, false);
    }

    if (graph.getWidth() < 38) return;        // on its way in or out
    juce::Path box; box.addRoundedRectangle (graph, 13);
    {
        juce::Graphics::ScopedSaveState keep (g);
        g.reduceClipRegion (box);
        g.setGradientFill (fade (graph, { rgb (0x032d38), rgb (0x011e27), rgb (0x001a21), rgb (0x001a21), rgb (0x001c23) })); g.fillRect (graph);
        if (on)
        {
            // As many levels as fit, the round ones first.
            float marks[24]; int marked = 0;
            for (float db : { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -3.0f, -9.0f, -1.0f, -2.0f, -4.0f, 1.0f, 3.0f, -5.0f, -7.0f, -8.0f, -10.0f, -15.0f, -30.0f })
            {
                const float at = levelY (dbToGain (db)); bool clear = at > graph.getY() + 12 && at < floorY - 10;
                for (int i = 0; i < marked; ++i) clear = clear && std::abs (levelY (dbToGain (marks[i])) - at) > 30;
                if (clear) marks[marked++] = db;
            }
            g.setColour (Look::grid);
            for (int i = 0; i < marked; ++i) g.fillRect (graph.withTrimmedLeft (34).withY (levelY (dbToGain (marks[i]))).withHeight (1));

            // New sound comes in on the right and moves to the left. Normally four slices make a point.
            // Stretched, the points get finer, so the wave gains detail.
            const float stretch = proc.stretch[which];
            const int size = stretch < 1.01f ? 4 : stretch <= 2.0f ? 2 : 1;
            const float step = 0.25f * stretch * (float) size;      // from point to point
            const auto newest = std::min ((history.newest + 1) / size - 1, (juce::int64) (history.position / size) + 1);
            const int count = (int) (graph.getWidth() / step) + 4;
            std::vector<History::Slice> points; points.reserve ((size_t) count);
            for (int i = 0; i < count; ++i) points.push_back (history.group (newest - i, size));
            const float start = graph.getRight() + 1.0f - (float) (history.position / size - (double) newest) * step;
            auto x = [&] (int i) { return i == 0 ? std::max (start, graph.getRight() + 1.0f) : start - (float) i * step; };
            // The louder of left and right, and of the wave's upward and downward swings.
            auto shape = [&] (auto&& level)
            {
                juce::Path p; p.startNewSubPath (x (0), floorY);
                for (int i = 0; i < count; ++i) p.lineTo (x (i), levelY (std::min (1.5f, level (points[(size_t) i]))));
                p.lineTo (x (count - 1), floorY); p.closeSubPath(); return p;
            };
            const auto lifted = shape ([] (const History::Slice& s) { return s.lifted; });
            if (which == 0)             // only the sound itself: lifted parts are simply taller
            {
                g.setGradientFill (fade (graph, { rgb (0x22f0d6), rgb (0x16e6cc), rgb (0x0cc9b5), rgb (0x028a83), rgb (0x00585c), rgb (0x004f55) })); g.fillPath (lifted);
            }
            else
            {
                // A peak that goes over the line is drawn as one solid shape, cut by the line.
                const float roof = dbToGain ((float) ceiling->getValue()), line = levelY (roof);
                const auto held = shape ([roof] (const History::Slice& s) { return s.lifted > roof ? s.lifted : s.limited; });
                {
                    juce::Graphics::ScopedSaveState below (g); g.reduceClipRegion (graph.withTop (line).getSmallestIntegerContainer());
                    g.setColour (Look::faint); g.fillPath (lifted);
                    g.setGradientFill (fade (graph.withTop (std::min (line, floorY - 1)), { rgb (0x14dec6), rgb (0x04b8a8), rgb (0x02958c), rgb (0x016d6b), rgb (0x00575b), rgb (0x004f55) })); g.fillPath (held);
                }
                {
                    juce::Graphics::ScopedSaveState above (g); g.reduceClipRegion (graph.withBottom (line).toNearestInt());
                    g.setColour (rgb (0x05585b)); g.fillPath (lifted);
                }
                g.setColour (Look::edge.withAlpha (0.18f)); g.fillRect (Rect (graph.getX(), line - 2, graph.getWidth(), 4));
                g.setColour (Look::bright); g.fillRect (Rect (graph.getX(), line - 0.7f, graph.getWidth(), 1.4f));

                juce::Path p; p.startNewSubPath (x (0), graph.getY());      // how far it is held back, from the top
                for (int i = 0; i < count; ++i) p.lineTo (x (i), graph.getY() + 1 + (1.0f - points[(size_t) i].reduction) * 130.0f);
                p.lineTo (x (count - 1), graph.getY()); p.closeSubPath();
                g.setGradientFill (fade (graph, { rgb (0x7dfbf4), rgb (0x3df3dc), rgb (0x2bd9c4) })); g.fillPath (p);
            }

            // The scale. Dragging it up or down makes the wave longer or shorter.
            const bool busy = hot == scale || grabbed == scale;
            g.setColour (Look::well.withAlpha (busy ? 0.8f : 0.45f)); g.fillRect (graph.withWidth (34));
            g.setFont (Look::font (11.5f)); g.setColour (busy ? Look::change : Look::words);
            for (int i = 0; i < marked; ++i) g.drawText (decibels (marks[i], true).upToFirstOccurrenceOf (".", false, false), Rect (graph.getX(), levelY (dbToGain (marks[i])) - 8, 34, 16), Align::centred, false);
            if (busy || stretch > 1.01f)
            {
                const auto tag = Rect (graph.getX() + 40, floorY - 30, 44, 22);
                g.setColour (Look::well.withAlpha (0.85f)); g.fillRoundedRectangle (tag, 6);
                g.setColour (Look::words); g.drawText (juce::String (stretch, 1) + "x", tag, Align::centred, false);
            }
        }
        else
        {
            g.setColour (Look::off); g.setFont (Look::font (15)); g.drawText ("Bypassed", graph, Align::centred, false);
        }
    }
    // Light along the glass: strongest at the bottom, with a soft inner edge.
    if (on)
    {
        g.setGradientFill (fade (graph, { rgb (0x3aa0ac).withAlpha (0.25f), rgb (0x1f7f8c).withAlpha (0.12f), rgb (0x1f7f8c).withAlpha (0.12f), Look::mint.withAlpha (0.28f) }));
        juce::Path inner; inner.addRoundedRectangle (graph.reduced (1.5f), 11); g.strokePath (inner, juce::PathStrokeType (3.0f));
        g.setGradientFill (fade (graph, { rgb (0x6fc0cc), rgb (0x2b7f90), rgb (0x2b7f90), rgb (0x2f93a0), rgb (0x5ff0de) }));
    }
    else g.setColour (rgb (0x1d4657));
    g.strokePath (box, juce::PathStrokeType (1.3f));
    if (hot == edge)
    {
        g.setColour (Look::change);
        g.fillRoundedRectangle (Rect (which == 1 ? graph.getX() - 1 : graph.getRight() - 3, graph.getCentreY() - 40, 4, 80), 2);
    }
}

//==============================================================================
GainView::GainView (LowkeyProcessor& p, const char* id, const juce::String& n)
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
MeterView::MeterView (LowkeyProcessor& p) : proc (p)
{
    setTitle ("Loudness. Click to start over."); setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void MeterView::paint (juce::Graphics& g)
{
    {   // How much louder everything is than it came in, over the last three seconds.
        const Rect box (18, 0, 84, 56);
        g.setGradientFill (fade (box, { rgb (0x7dffdf), rgb (0x62f6d0), rgb (0x55ebc6) })); g.fillRoundedRectangle (box, 9);
        g.setColour (Look::bright.withAlpha (0.45f)); g.drawRoundedRectangle (box.reduced (0.6f), 9, 1.1f);
        g.setColour (Look::ink); g.setFont (Look::font (22)); g.drawText (decibels (louder, true), box.withHeight (38).translated (0, 1), Align::centred, false);
        g.setFont (Look::font (11.5f)); g.drawText ("dB louder", box.withTop (box.getBottom() - 23), Align::centredTop, false);
    }
    g.addTransform (juce::AffineTransform::translation (0, 106));       // the LUFS meter, under the box
    const Rect tube (43, 0, 34, 360);        // on the middle of the box
    auto y = [] (float lufs) { return 8.0f + 344.0f * juce::jlimit (0.0f, 1.0f, -lufs / 30.0f); };
    const float now = proc.momentary, recent = proc.shortTerm, whole = proc.whole, peak = proc.peak;
    juce::Path shape; shape.addRoundedRectangle (tube, 7);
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
    g.setGradientFill (fade (tube, { rgb (0x4d92a6), rgb (0x2a6379), rgb (0x4fd6cc) })); g.drawRoundedRectangle (tube.reduced (0.5f), 7, 1.1f);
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
void LowkeyEditor::Backdrop::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    juce::ColourGradient deep (rgb (0x07263c), 0, 0, rgb (0x043042), 0, r.getBottom(), false);
    deep.addColour (0.06, rgb (0x041a2d)); deep.addColour (0.3, rgb (0x031625)); deep.addColour (0.8, rgb (0x031424)); deep.addColour (0.93, rgb (0x031d30));
    g.setGradientFill (deep); g.fillAll();
    auto pool = [&] (juce::Colour c, float x, float y, float reach)      // soft light on the background
    { g.setGradientFill ({ c, x, y, c.withAlpha (0.0f), x + reach, y, true }); g.fillEllipse (x - reach, y - reach, reach * 2, reach * 2); };
    pool (rgb (0x0b4a86).withAlpha (0.16f), 0, 520, 420); pool (rgb (0x0b4a86).withAlpha (0.18f), r.getRight(), 330, 460);
    pool (rgb (0x0b7f8c).withAlpha (0.16f), 260, 860, 330); pool (rgb (0x0b7f8c).withAlpha (0.14f), 660, 870, 330);
    glow (g, { 994, 169, 84, 56 }, 9, Look::mint, 12, 0.10f);           // around the dB louder box
    glow (g, { 1019, 275, 34, 360 }, 7, Look::mint, 12, 0.07f);         // and the meter
    g.setColour (Look::edge.withAlpha (0.10f)); g.drawRect (r, 1.5f);

    g.setColour (Look::name);
    const float k = 0.053f; const auto place = juce::AffineTransform::scale (k).translated (20, 15);
    const auto drips = juce::Drawable::parseSVGPath (Title::drips);
    g.fillPath (juce::Drawable::parseSVGPath (Title::outline), place);
    g.strokePath (juce::Drawable::parseSVGPath (Title::strokes), { Title::pen * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded }, place);
    g.strokePath (drips, { Title::drip * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded }, place);
    for (juce::Path::Iterator i (drips); i.next();) if (i.elementType == juce::Path::Iterator::lineTo) g.fillEllipse (Rect (Title::drop, Title::drop).withCentre ({ i.x1, i.y1 }).transformedBy (place));

    g.setColour (Look::words); g.setFont (Look::font (18)); g.drawText ("LUFS", 994, 233, 84, 36, Align::centred, false);
    auto mark = juce::Drawable::parseSVGPath (Logo::outline); mark.setUsingNonZeroWinding (false);
    g.setColour (rgb (0x569eac)); g.fillPath (mark, mark.getTransformToScaleToFit (1035, 768, 111, 20, true, juce::Justification::centredRight));
}

LowkeyEditor::LowkeyEditor (LowkeyProcessor& p)
    : AudioProcessorEditor (p), proc (p), input (p, ParamIDs::input, "Input"), output (p, ParamIDs::output, "Output"), lift (0, p, history, shown), limit (1, p, history, shown), meter (p),
      listenAttachment (p.apvts, ParamIDs::difference, listen)
{
    setLookAndFeel (&*look);
    addAndMakeVisible (page); page.setSize (designWidth, designHeight);
    page.addAndMakeVisible (backdrop); backdrop.setBounds (page.getLocalBounds()); backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true); backdrop.setOpaque (true);
    for (auto* s : { &limit, &lift }) page.addAndMakeVisible (s);
    for (auto* s : { &limit, &lift }) page.addAndMakeVisible (s->head);
    for (auto* s : { &limit, &lift }) page.addChildComponent (s->card);
    page.addAndMakeVisible (input); input.setBounds (-4, 0, 86, 700);
    page.addAndMakeVisible (output); output.setBounds (1098, 0, 86, 700);
    page.addAndMakeVisible (meter); meter.setBounds (976, 169, 120, 584);
    page.addAndMakeVisible (listen); listen.setBounds (1021, 101, 31, 31);      // in line with the power buttons
    page.addChildComponent (listen.card); listen.card.setBounds (874, 146, 268, 176);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) designWidth / designHeight);
    setResizeLimits (707, 480, 2356, 1600);
    setSize (942, 640);
    step (0);
    startTimerHz (60);
}

LowkeyEditor::~LowkeyEditor() { stopTimer(); setLookAndFeel (nullptr); }
void LowkeyEditor::paint (juce::Graphics& g) { g.fillAll (Look::window); }
void LowkeyEditor::resized() { page.setTransform (juce::AffineTransform::scale ((float) getWidth() / designWidth)); }

void LowkeyEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    step (lastTime > 0 ? juce::jlimit (0.0, 0.1, now - lastTime) : 0.0);
    lastTime = now;
}

void LowkeyEditor::step (double seconds)
{
    proc.readColumns ([this] (const Column& c) { history.add (c); });
    // Slices arrive in lumps. Moving at an even pace a little behind them keeps the drift smooth.
    const double gap = ((double) history.newest - history.position) / Engine::columnsPerSecond;       // in seconds
    if (gap > 1 || seconds <= 0) history.position = (double) history.newest;
    else history.position = std::min ((double) history.newest, history.position + seconds * Engine::columnsPerSecond * (1.0 + 6.0 * (gap - 0.075)));

    sinceReading += seconds;
    const bool readings = sinceReading > 0.4 || seconds <= 0;
    if (readings) sinceReading = 0;
    const float glide = seconds > 0 ? 1.0f - (float) std::exp (-seconds * 13.0) : 1.0f;
    for (int i = 0; i < 2; ++i)
    {
        const float open = proc.folded[i] ? 0.0f : 1.0f;
        shown.open[i] += (open - shown.open[i]) * glide; if (std::abs (open - shown.open[i]) < 0.003f) shown.open[i] = open;
    }
    shown.width[0] += (proc.width[0] - shown.width[0]) * glide; if (std::abs (proc.width[0] - shown.width[0]) < 0.4f) shown.width[0] = proc.width[0];
    shown.width[1] = LowkeyProcessor::panelsWidth - shown.width[0];

    const int right = StageView::left + (int) LowkeyProcessor::panelsWidth, middle = StageView::left + juce::roundToInt (shown.width[0]);
    lift.setBounds (StageView::left, 0, middle - StageView::left, StageView::height); limit.setBounds (middle, 0, right - middle, StageView::height);
    for (auto* s : { &lift, &limit })
    {
        if (shown.open[s->which] > 0 && shown.open[s->which] < 1) s->repaint();
        const int tall = s->which == 0 ? 204 : 222, bottom = s->which == 0 ? 676 : 714;
        s->card.setBounds (juce::jlimit (36, designWidth - 36 - 268, s->getX() + s->inset), bottom - tall, 268, tall);
        s->refresh (readings);
    }
    // The names stay over their graphs. The power button goes to the end of the graph, or right beside the name when the
    // graph is away. Where the two would meet, Limit's name gives way, then Lift's button.
    auto wide = [&] (StageView& s, int from) { const float least = (float) s.head.least(); return juce::roundToInt (least + std::max (0.0f, (float) (s.getRight() - from) - least) * shown.open[s.which]); };
    const int first = StageView::left + lift.inset + 2, most = right - limit.head.least();
    const int second = juce::jlimit (first + lift.head.least() + 26, most, limit.getX() + limit.inset + 2);
    lift.head.place (first, std::min (wide (lift, first), second - 26 - first)); limit.head.place (second, wide (limit, second));

    for (auto* v : { &input, &output }) if (readings || v->gain.isMouseButtonDown()) v->repaint();
    if (readings) meter.louder = proc.louder;
    meter.repaint();
}
