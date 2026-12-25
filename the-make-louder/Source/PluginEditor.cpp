#include "PluginEditor.h"
#include "BinaryData.h"

using Rect = juce::Rectangle<float>;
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

void History::add (const Column& c)
{
    newest = (newest + 1) & 1023;
    auto& s = slices[(size_t) newest];
    const int a = c.clipFirst ? 1 : 0;          // where Inflate sits in the path
    s.in[0] = c.stage[a];     s.out[0] = c.stage[a + 1];
    s.in[1] = c.beforeClip;   s.out[1] = c.stage[2 - a];
    s.in[2] = c.beforeLimit;  s.out[2] = c.stage[3];
    s.reduction = c.reduction;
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
    if (kind == big || kind == small)
    {
        const float k = kind == big ? 1.0f : 0.5f;
        const auto track = r.withSizeKeepingCentre (12 * k, r.getHeight());
        g.setColour (Look::groove); g.fillRoundedRectangle (track, 6 * k);
        g.setColour (lit ? Look::bar : Look::line); 
        if (getMinimum() < 0)       // up or down from the middle
            g.fillRect (track.withTop (std::min (at, r.getCentreY())).withBottom (std::max (at, r.getCentreY())));
        else
            g.fillRoundedRectangle (track.withTop (at), 6);
        const auto cap = Rect (60 * k, 36 * k).withCentre ({ r.getCentreX(), at });
        for (int i = 4; i > 0; --i) { g.setColour (juce::Colours::black.withAlpha (0.11f)); g.fillRoundedRectangle (cap.translated (0, 3 * k).expanded (k * (float) i), k * (7.0f + (float) i)); }
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a525c), 0, cap.getY(), juce::Colour (0xff22282e), 0, cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 7 * k);
        g.setColour (juce::Colour (0xff67717c)); g.drawRoundedRectangle (cap.reduced (0.5f), 7 * k, 1);
        g.setColour (Look::words); g.fillRect (cap.withSizeKeepingCentre (60 * k - 2, kind == big ? 2.5f : 2.0f));
    }
    else if (kind == ceiling)
    {
        const auto tag = Rect (r.getWidth(), 24).withCentre ({ r.getCentreX(), at });
        g.setColour (Look::bright); g.fillRoundedRectangle (tag, 6);
        g.setColour (Look::well); g.setFont (Look::font (13)); g.drawText (decibels ((float) getValue(), false), tag, Align::centred, false);
    }
    else
    {
        g.setColour (Look::groove); g.fillRoundedRectangle (r.withSizeKeepingCentre (r.getWidth(), 4), 2);
        g.setColour (lit ? Look::cap : Look::line); g.fillRoundedRectangle (Rect (12, 20).withCentre ({ at, r.getCentreY() }), 4);
    }
}

juce::Slider::SliderLayout FlatLook::getSliderLayout (juce::Slider& s)
{
    const auto r = s.getLocalBounds();
    if (auto* f = dynamic_cast<Fader*> (&s))
        return { f->kind == Fader::feel ? r.reduced (6, 0) : r.reduced (0, f->kind == Fader::big ? 18 : f->kind == Fader::small ? 9 : 12), {} };
    return { r, {} };
}

//==============================================================================
FlatButton::FlatButton (const juce::String& words, bool p) : juce::Button (words), power (p)
{
    setClickingTogglesState (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void FlatButton::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    if (power)
    {
        g.setColour (Look::button.brighter (over ? 0.12f : 0.0f)); g.fillEllipse (r);
        g.setColour (Look::line); g.drawEllipse (r, 1);
        juce::Path p; const auto c = r.getCentre();
        p.addCentredArc (c.x, c.y + 0.8f, 7, 7, 0, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
        p.startNewSubPath (c.x, c.y - 8); p.lineTo (c.x, c.y - 0.5f);
        g.setColour (on && lit ? Look::bright : Look::line.brighter (0.2f));
        g.strokePath (p, { 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
        return;
    }
    const bool small = getHeight() < 40;
    const float corner = small ? 7.0f : 10.0f;
    const auto shade = [this] (juce::Colour c) { return lit ? c : c.withMultipliedAlpha (0.45f); };
    g.setColour (shade (on ? Look::words : Look::button.brighter (over ? 0.12f : 0.0f))); g.fillRoundedRectangle (r, corner);
    g.setColour (shade (on ? Look::words : Look::line)); g.drawRoundedRectangle (r, corner, 1);
    g.setColour (shade (on ? Look::well : Look::words.darker (0.1f))); g.setFont (Look::font (small ? 12.0f : 14.0f)); g.drawText (getButtonText(), r, Align::centred, false);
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
    const Rect graph (92, 150, 268, 520);
}

InfoCard::InfoCard (int s) : stage (s) { setInterceptsMouseClicks (false, false); }

void InfoCard::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (0xff2c343c)); g.fillRoundedRectangle (r, 10);
    g.setColour (Look::line); g.drawRoundedRectangle (r, 10, 1);
    const auto& w = words[stage];
    juce::AttributedString text; text.setWordWrap (juce::AttributedString::byWord); text.setLineSpacing (3);
    text.append (juce::String (w.low) + "\n", Look::font (14), Look::change);
    text.append (juce::String (w.aboutLow) + "\n", Look::font (13), Look::words);
    text.append ("\n", Look::font (4), Look::words);
    text.append (juce::String (w.high) + "\n", Look::font (14), Look::change);
    text.append (w.aboutHigh, Look::font (13), Look::words);
    if (stage == 1)
    {
        text.append ("\n", Look::font (13), Look::words); text.append ("\n", Look::font (4), Look::words);
        text.append ("Protect 808\n", Look::font (14), Look::change);
        text.append ("When the bass goes over the line, turns everything down a little first, so it stays clean.", Look::font (13), Look::words);
    }
    juce::TextLayout layout; layout.createLayout (text, r.getWidth() - 28);
    layout.draw (g, r.withSizeKeepingCentre (r.getWidth() - 28, layout.getHeight()));
}

void InfoMark::paint (juce::Graphics& g)
{
    const bool over = card.isVisible();
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (16, 16);
    g.setColour (over ? Look::change : Look::quiet); g.drawEllipse (r, 1.3f);
    g.setFont (Look::font (11)); g.drawText ("i", r, Align::centred, false);
}

StageView::StageView (int w, MakeLouderProcessor& p, History& h)
    : which (w), proc (p), history (h),
      amount (Fader::big, juce::String (words[w].name) + " " + juce::String (words[w].unit).toLowerCase()),
      feel (Fader::feel, juce::String (words[w].low) + " to " + words[w].high),
      ceiling (Fader::ceiling, juce::String (words[w].name) + " ceiling"),
      power (juce::String (words[w].name) + " on", true),
      card (w), info (card),
      powerAttachment (p.apvts, words[w].on, power)
{
    addAndMakeVisible (amount); amount.setBounds (12, 184, 60, 440);
    addAndMakeVisible (power);  power.setBounds (316, 94, 44, 44);
    addAndMakeVisible (feel);
    addAndMakeVisible (info); info.setBounds (338, 726, 24, 24);
    addChildComponent (card); card.setBounds (92, w == 1 ? 466 : 556, 268, w == 1 ? 248 : 158);
    const int left = w == 2 ? 62 : 50, right = left + 24;
    feel.setBounds (92 + left, 718, 268 - left - right, 40);
    sliders.add (new juce::AudioProcessorValueTreeState::SliderAttachment (p.apvts, words[w].amount, amount));
    sliders.add (new juce::AudioProcessorValueTreeState::SliderAttachment (p.apvts, words[w].feel, feel));
    if (w == 1)
    {
        addAndMakeVisible (protect); protect.setBounds (204, 102, 100, 28);
        protectAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ParamIDs::protect, protect);
    }
    if (w > 0)
    {
        sliders.add (new juce::AudioProcessorValueTreeState::SliderAttachment (p.apvts, w == 1 ? ParamIDs::clipCeiling : ParamIDs::limitCeiling, ceiling));
        addAndMakeVisible (ceiling);
        const int top = juce::roundToInt (floorY - unit) - 12;
        ceiling.setBounds (298, top, 58, juce::roundToInt (unit * (1.0f - dbToGain (-12))) + 24);
    }
    setSize (width, height);
}

bool StageView::isOn() const { return value (words[which].on) > 0.5f && value (ParamIDs::bypass) < 0.5f; }
int StageView::homeX() const { return 146 + 360 * (which == 2 ? 2 : (value (ParamIDs::clipFirst) > 0.5f) ? 1 - which : which); }

void StageView::refresh (bool readings)
{
    const bool on = isOn();
    if (on != amount.lit) { amount.lit = feel.lit = power.lit = protect.lit = on; repaint(); }
    ceiling.setVisible (which > 0 && on);
    if (readings)
    {
        float most = 0, sum = 0; int counted = 0;
        for (int i = 1; i < 40; ++i)
        {
            const auto& s = history.ago (i);
            const float change = which == 2 ? s.reduction : s.out[which] / std::max (1.0e-6f, s.in[which]);
            if (s.in[which] < 0.001f) continue;
            const float db = gainToDb (change);
            most = std::min (most, db); sum += db; ++counted;
        }
        reading = which == 0 ? (counted ? sum / (float) counted : 0.0f) : most;
        repaint (92, 676, 268, 40); repaint (0, 146, 92, 38);
    }
    repaint (graph.toNearestInt());
}

bool StageView::onName (juce::Point<int> p) const { return which < 2 && juce::Rectangle<int> (92, 94, which == 1 ? 108 : 200, 44).contains (p); }
void StageView::mouseMove (const juce::MouseEvent& e) { setMouseCursor (onName (e.getPosition()) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); }
void StageView::mouseDown (const juce::MouseEvent& e)
{
    if (! onName (e.getPosition())) return;
    dragging = true; grabbedAt = e.getPosition().x; toFront (false); repaint();
}
void StageView::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const int x = juce::jlimit (146, 506, getX() + e.getPosition().x - grabbedAt);
    setTopLeftPosition (x, getY());
    const bool right = x > 326;
    setOrder (which == 0 ? right : ! right);
}
void StageView::mouseUp (const juce::MouseEvent&) { dragging = false; repaint(); }

void StageView::setOrder (bool clipFirst)
{
    if ((value (ParamIDs::clipFirst) > 0.5f) == clipFirst) return;
    auto* p = proc.apvts.getParameter (ParamIDs::clipFirst);
    p->beginChangeGesture(); p->setValueNotifyingHost (clipFirst ? 1.0f : 0.0f); p->endChangeGesture();
}

void StageView::paint (juce::Graphics& g)
{
    const auto& w = words[which];
    const bool on = isOn(), diff = value (ParamIDs::difference) > 0.5f;
    const auto grey = juce::Colour (0xff8a949f), ink = on ? Look::bright : grey;

    if (dragging) { g.setColour (Look::window.brighter (0.05f)); g.fillRoundedRectangle (getLocalBounds().toFloat().withTop (84), 14); }
    g.setColour (Look::line); g.fillRect (Rect (0, floorY - 2, (float) width, 2));

    if (which < 2)
    {
        g.setColour (Look::quiet);
        for (int x : { 96, 104 }) for (int y : { 109, 116, 123 }) g.fillEllipse ((float) x - 2, (float) y - 2, 4, 4);
    }
    g.setColour (on ? Look::change : grey); g.setFont (Look::font (26)); g.drawText (w.name, which < 2 ? 120 : 92, 94, 190, 44, Align::centredLeft, false);

    g.setColour (Look::words); g.setFont (Look::font (17));
    const float v = value (w.amount);
    g.drawText (which == 0 ? juce::String (juce::roundToInt (v * 100)) + "%" : decibels (v, true) + " dB", -2, 148, 90, 30, Align::centred, false);
    g.setColour (Look::quiet); g.setFont (Look::font (13)); g.drawText (w.unit, 0, 634, 84, 24, Align::centred, false);
    g.drawText (w.low, 92, 718, 70, 40, Align::centredLeft, false); g.drawText (w.high, 264, 718, 70, 40, Align::centredRight, false);
    g.setFont (Look::font (14)); g.drawText (w.readout, 92, 680, 130, 30, Align::centredLeft, false);
    g.setColour (ink); g.setFont (Look::font (18)); g.drawText (on ? decibels (reading, true) + " dB" : juce::String ("Off"), 220, 680, 140, 30, Align::centredRight, false);

    juce::Path box; box.addRoundedRectangle (graph, 10);
    {
        juce::Graphics::ScopedSaveState keep (g);
        g.reduceClipRegion (box);
        g.setColour (Look::well); g.fillRect (graph);
        if (on)
        {
            g.setColour (Look::grid);
            for (float db : { 0.0f, -6.0f, -12.0f }) g.fillRect (Rect (graph.getX(), floorY - unit * dbToGain (db), graph.getWidth(), 1));

            const int count = (int) graph.getWidth() + 3, behind = juce::jlimit (0, 60, (int) std::ceil (history.newest - history.position));
            const float shift = (float) (history.position + behind - history.newest);        // 0..1 of a slice
            auto x = [&] (int i) { return graph.getX() + (float) i - 1.0f + shift; };
            auto slice = [&] (int i) -> const History::Slice& { return history.ago (i + behind); };
            // The louder of left and right, and of the wave's upward and downward swings.
            auto shape = [&] (bool incoming)
            {
                juce::Path p; p.startNewSubPath (x (0), floorY);
                for (int i = 0; i < count; ++i) { const auto& s = slice (i); p.lineTo (x (i), floorY - unit * std::min (1.5f, incoming ? s.in[which] : s.out[which])); }
                p.lineTo (x (count - 1), floorY); p.closeSubPath(); return p;
            };
            const auto in = shape (true), out = shape (false);
            if (which == 0)             // what is added, on top of what came in
            {
                g.setColour (Look::change); g.fillPath (out);
                g.setColour (diff ? Look::well : Look::wave); g.fillPath (in);
            }
            else
            {
                const float line = floorY - unit * dbToGain ((float) ceiling.getValue());
                if (! diff) { g.setColour (Look::faint); g.fillPath (in); g.setColour (Look::wave); g.fillPath (out); }
                {
                    juce::Graphics::ScopedSaveState above (g);      // over the line: shaved off by Clip
                    g.reduceClipRegion (graph.withBottom (line).toNearestInt());
                    g.setColour (which == 1 ? Look::change : Look::faint); g.fillPath (in);
                }
                g.setColour (Look::bright); g.fillRect (Rect (graph.getX(), line - 0.5f, graph.getWidth(), 1));
            }
            if (which == 2)
            {
                juce::Path p; p.startNewSubPath (x (0), graph.getY());
                for (int i = 0; i < count; ++i) p.lineTo (x (i), graph.getY() + 1 + (1.0f - slice (i).reduction) * 130.0f);
                p.lineTo (x (count - 1), graph.getY()); p.closeSubPath();
                g.setColour (Look::change); g.fillPath (p);
            }
        }
        else
        {
            g.setColour (Look::quiet); g.setFont (Look::font (15)); g.drawText ("Bypassed", graph, Align::centred, false);
        }
    }
    g.setColour (on ? Look::line : juce::Colour (0xff2b3138)); g.strokePath (box, juce::PathStrokeType (1.0f));
}

//==============================================================================
InputView::InputView (MakeLouderProcessor& p)
    : gain (Fader::small, "Input gain"), attachment (p.apvts, ParamIDs::input, gain)
{
    addAndMakeVisible (gain); gain.setBounds (22, 404, 40, 220);
}

void InputView::paint (juce::Graphics& g)
{
    g.setColour (Look::bright); g.setFont (Look::font (18)); g.drawText ("Input", 0, 330, 84, 36, Align::centred, false);
    g.setColour (Look::words); g.setFont (Look::font (15)); g.drawText (decibels ((float) gain.getValue(), true) + " dB", -3, 368, 92, 30, Align::centred, false);
    g.setColour (Look::quiet); g.setFont (Look::font (13)); g.drawText ("GAIN", 0, 634, 84, 24, Align::centred, false);
}

//==============================================================================
MeterView::MeterView (MakeLouderProcessor& p) : proc (p)
{
    setTitle ("Loudness. Click to start over."); setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void MeterView::paint (juce::Graphics& g)
{
    {   // What Clip and Limit add, at the same peak level.
        const Rect box (0, 0, 84, 56);
        const bool given = proc.apvts.getRawParameterValue (ParamIDs::bypass)->load() < 0.5f;
        const float gained = given ? proc.gained.load() : 0.0f;
        g.setColour (Look::pale); g.fillRoundedRectangle (box, 9);
        g.setColour (Look::well); g.setFont (Look::font (22)); g.drawText ((gained < 0.05f ? juce::String ("0.0") : decibels (gained, true)), box.withHeight (38).translated (0, 1), Align::centred, false);
        g.setFont (Look::font (11.5f)); g.drawText ("dB louder", box.withTop (box.getBottom() - 23), Align::centredTop, false);
    }
    g.addTransform (juce::AffineTransform::translation (0, 106));       // the LUFS meter, under the box
    const Rect tube (0, 0, 34, 360);
    auto y = [] (float lufs) { return 8.0f + 344.0f * juce::jlimit (0.0f, 1.0f, -lufs / 30.0f); };
    const float now = proc.momentary, recent = proc.shortTerm, whole = proc.whole, peak = proc.peak;
    juce::Path shape; shape.addRoundedRectangle (tube, 7);
    {
        juce::Graphics::ScopedSaveState keep (g); g.reduceClipRegion (shape);
        g.setColour (Look::well); g.fillRect (tube);
        if (now > -30) { g.setColour (Look::bar); g.fillRect (tube.withTop (y (now))); }
        if (whole > -30) { g.setColour (juce::Colours::white); g.fillRect (Rect (0, y (whole) - 1, tube.getWidth(), 2)); }
    }
    const auto minus = juce::String::fromUTF8 ("\xe2\x88\x92");
    g.setColour (Look::quiet); g.setFont (Look::font (12));
    for (int l : { 0, -6, -9, -14, -20, -30 })
    {
        const float at = juce::jlimit (8.0f, 352.0f, y ((float) l));
        g.fillRect (Rect (39, at - 0.5f, 6, 1)); g.drawText (l == 0 ? juce::String ("0") : minus + juce::String (-l), 51, juce::roundToInt (at) - 8, 33, 16, Align::centredLeft, false);
    }
    auto show = [] (float v) { return v <= Loudness::silence ? juce::String::fromUTF8 ("\xe2\x80\x93") : decibels (v, false); };
    g.setColour (Look::words); g.setFont (Look::font (28)); g.drawText (show (recent), 0, 368, 84, 36, Align::centredLeft, false);
    g.setFont (Look::font (12)); g.drawText (show (whole), 40, 432, 44, 18, Align::centredRight, false);
    g.drawText (peak > 0.0001f ? decibels (gainToDb (peak), true) : show (-99), 40, 454, 44, 18, Align::centredRight, false);
    g.setColour (Look::quiet); g.drawText ("Right now", 0, 404, 84, 16, Align::centredLeft, false);
    g.drawText ("Song", 0, 432, 44, 18, Align::centredLeft, false); g.drawText ("Peak", 0, 454, 44, 18, Align::centredLeft, false);
}

//==============================================================================
void MakeLouderEditor::Page::paint (juce::Graphics& g)
{
    g.fillAll (Look::window);
    g.setColour (Look::words); g.setFont (Look::font (22)); g.drawText ("The Make Louder", 36, 22, 400, 44, Align::centredLeft, false);
    g.setFont (Look::font (18)); g.drawText ("LUFS", 1282, 158, 84, 36, Align::centredLeft, false);
    g.setColour (Look::line); g.fillRect (Rect (0, StageView::floorY - 2, 1250, 2));
    g.setColour (juce::Colour (0xff8a949f)); g.setFont (Look::font (14)); g.drawText ("ALL MY WAVS", 1166, 754, 200, 20, Align::centredRight, false);
}

MakeLouderEditor::MakeLouderEditor (MakeLouderProcessor& p)
    : AudioProcessorEditor (p), proc (p), input (p), inflate (0, p, history), clip (1, p, history), limit (2, p, history), meter (p),
      differenceAttachment (p.apvts, ParamIDs::difference, difference), bypassAttachment (p.apvts, ParamIDs::bypass, bypass)
{
    addAndMakeVisible (page); page.setSize (designWidth, designHeight);
    for (auto* s : { &limit, &clip, &inflate }) { page.addAndMakeVisible (s); s->setTopLeftPosition (s->homeX(), 0); }
    page.addAndMakeVisible (input); input.setBounds (36, 0, 96, 700);
    page.addAndMakeVisible (meter); meter.setBounds (1282, 94, 84, 584);
    page.addAndMakeVisible (difference); difference.setBounds (956, 22, 180, 44);
    page.addAndMakeVisible (bypass); bypass.setBounds (1148, 22, 218, 44);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) designWidth / designHeight);
    setResizeLimits (842, 480, 2804, 1600);
    setSize (1122, 640);
    step (0);
    startTimerHz (60);
}

MakeLouderEditor::~MakeLouderEditor() { stopTimer(); }
void MakeLouderEditor::paint (juce::Graphics& g) { g.fillAll (Look::window); }
void MakeLouderEditor::resized() { page.setTransform (juce::AffineTransform::scale ((float) getWidth() / designWidth)); }

void MakeLouderEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    step (lastTime > 0 ? juce::jlimit (0.0, 0.1, now - lastTime) : 0.0);
    lastTime = now;
}

void MakeLouderEditor::step (double seconds)
{
    proc.readColumns ([this] (const Column& c)
    {
        history.add (c);
        if (history.newest == 0) history.position -= 1024;
    });
    // Slices arrive in lumps. Moving at an even pace a little behind them keeps the drift smooth.
    const double gap = history.newest - history.position;
    if (gap > 40 || seconds <= 0) history.position = history.newest;
    else history.position = std::min ((double) history.newest, history.position + seconds * Engine::columnsPerSecond * (1.0 + 0.15 * (gap - 3.0)));

    sinceReading += seconds;
    const bool readings = sinceReading > 0.4 || seconds <= 0;
    if (readings) sinceReading = 0;
    for (auto* s : { &inflate, &clip, &limit })
    {
        if (! s->dragging) s->setTopLeftPosition (s->homeX(), 0);
        s->refresh (readings);
    }
    if (readings || input.gain.isMouseButtonDown()) input.repaint();
    meter.repaint();
}
