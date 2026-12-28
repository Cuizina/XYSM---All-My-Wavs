#include "PluginEditor.h"
#include "Logo.h"
#include <BinaryData.h>

namespace
{
const juce::Colour light { 0xffffe4ee }, paper { 0xffffc6dc }, soft { 0xfff99fc4 }, body { 0xfff27dae }, dark { 0xffd84d84 }, deep { 0xff9c1f5a };
const juce::Rectangle<float> logoArea { 4, 38, 492, 492 * 1000.0f / 2000.0f };
constexpr float start = juce::MathConstants<float>::pi * 1.25f, finish = juce::MathConstants<float>::pi * 2.75f;

juce::Font font (float height)
{
    static const auto face = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratSemiBold_ttf, BinaryData::MontserratSemiBold_ttfSize);
    return juce::Font (juce::FontOptions (face).withHeight (height));
}
}

void PinkLook::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool)
{
    g.setColour (dark.withAlpha (over ? 1.0f : 0.6f));
    for (float i : { 0.25f, 0.55f }) g.drawLine ((float) w * i, (float) h, (float) w, (float) h * i, 1.5f);
}

Dial::Dial()
{
    setName ("Suck"); setTitle ("Suck");
    setSliderStyle (RotaryVerticalDrag); setTextBoxStyle (NoTextBox, true, 0, 0);
    setRotaryParameters (start, finish, true); setMouseDragSensitivity (220);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void Dial::paint (juce::Graphics& g)
{
    const auto centre = getLocalBounds().toFloat().getCentre();
    const float turn = start + (float) valueToProportionOfLength (getValue()) * (finish - start), ring = 66, cap = 52;
    const juce::PathStrokeType stroke (9, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path all; all.addCentredArc (centre.x, centre.y, ring, ring, 0, start, finish, true);
    g.setColour (soft); g.strokePath (all, stroke);
    if (turn > start + 0.01f) { juce::Path done; done.addCentredArc (centre.x, centre.y, ring, ring, 0, start, turn, true); g.setColour (dark); g.strokePath (done, stroke); }

    const auto round = juce::Rectangle<float> (cap * 2, cap * 2).withCentre (centre);
    const auto under = round.translated (0, 7).expanded (9);
    g.setGradientFill ({ dark.withAlpha (0.55f), under.getCentre(), dark.withAlpha (0.0f), { under.getRight(), under.getCentreY() }, true }); g.fillEllipse (under);
    g.setColour (deep); g.fillEllipse (round);
    juce::ColourGradient skin (juce::Colour (0xffffd2e4), centre.translated (-cap * 0.35f, -cap * 0.5f), dark, centre.translated (cap * 0.55f, cap * 1.05f), true);
    skin.addColour (0.45, body); g.setGradientFill (skin); g.fillEllipse (round.reduced (3));
    {   // The same gloss as on the letters.
        juce::Path gloss; gloss.addEllipse (-15, -6, 30, 12);
        g.setColour (juce::Colours::white.withAlpha (0.85f)); g.fillPath (gloss, juce::AffineTransform::rotation (-0.75f).translated (centre.x - 24, centre.y - 30));
    }
    juce::Path mark; mark.addRoundedRectangle (-4, -cap + 9, 8, 20, 4);
    g.setColour (deep); g.fillPath (mark, juce::AffineTransform::rotation (turn).translated (centre));
}

//==============================================================================
Page::Page (SuckyProcessor& p) : proc (p), attachment (p.apvts, ParamIDs::suck, dial)
{
    pinch.load (juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize));
    dial.onValueChange = [this] { repaint (200, 464, 100, 26); };
    addAndMakeVisible (dial); dial.setBounds (170, 316, 160, 150);
    setOpaque (true); setSize (side, side); settle();
    startTimerHz (60);
}

void Page::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    step ((float) juce::jlimit (0.0, 0.05, (now - last) * 0.001)); last = now;
}

void Page::step (float seconds)
{
    const float to = (float) dial.getValue();
    if (at == to && speed == 0) return;
    for (int i = 0; i < 8; ++i) { const float t = seconds / 8; speed += ((to - at) * 700 - speed * 26) * t; at += speed * t; }
    if (std::abs (to - at) < 0.0005f && std::abs (speed) < 0.005f) { at = to; speed = 0; }
    repaint (logoArea.expanded (20).getSmallestIntegerContainer());
}

void Page::settle() { at = (float) dial.getValue(); speed = 0; repaint(); }

void Page::paint (juce::Graphics& g)
{
    g.setGradientFill ({ light, { 250, 170 }, paper, { 250, 640 }, true }); g.fillAll();

    // Drawn at the size of the screen's own pixels, coarser while it moves, and only when it has moved.
    const float pixels = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int full = juce::jlimit (200, 1400, juce::roundToInt (logoArea.getWidth() * pixels)), width = speed == 0 ? full : std::min (full, 520);
    if (at != drawnAt || width != drawnWidth) { pinch.draw (at, width, logo, shadow); drawnAt = at; drawnWidth = width; }
    const float small = logoArea.getWidth() / (float) width * 8;
    g.drawImage (shadow, juce::Rectangle<float> ((float) shadow.getWidth() * small, (float) shadow.getHeight() * small).withPosition (logoArea.getX() - 4 * small, logoArea.getY() - 4 * small + 12));
    g.drawImage (logo, logoArea);

    g.setColour (deep); g.setFont (font (16)); g.drawText (proc.apvts.getParameter (ParamIDs::suck)->getCurrentValueAsText(), 200, 464, 100, 26, juce::Justification::centred, false);
    auto name = juce::Drawable::parseSVGPath (Logo::outline); name.setUsingNonZeroWinding (false);
    const auto place = name.getTransformToScaleToFit (juce::Rectangle<float> (394, 472, 86, 11), true);
    g.setColour (dark.interpolatedWith (deep, 0.6f)); g.fillPath (name, place.translated (-0.8f, 0.8f));   // its shadow, down to the left
    g.setColour (dark); g.fillPath (name, place);
}

SuckyEditor::SuckyEditor (SuckyProcessor& p) : AudioProcessorEditor (p), page (p)
{
    setLookAndFeel (&look); addAndMakeVisible (page);
    setResizable (true, true); getConstrainer()->setFixedAspectRatio (1);
    setResizeLimits (300, 300, 1000, 1000);
    setSize (Page::side, Page::side);
}
