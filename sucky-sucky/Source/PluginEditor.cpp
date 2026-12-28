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

void Box::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool on = getToggleState();
    const auto area = getLocalBounds().toFloat(); const auto centre = area.getCentre();
    if (down) g.addTransform (juce::AffineTransform::scale (0.94f, 0.94f, centre.x, centre.y));

    // The same balloon skin as the dial and the letters.
    const auto shape = area, inside = shape.reduced (1.3f * shape.getWidth() / 20); const float corner = shape.getWidth() * 0.4f;
    const auto lit = [&] (juce::Colour c) { return over ? c.brighter (0.06f) : c; };
    g.setColour (deep); g.fillRoundedRectangle (shape, corner);
    juce::ColourGradient skin (lit (on ? juce::Colour (0xffffd2e4) : dark), inside.getRelativePoint (0.3f, 0.2f), lit (on ? dark : deep), inside.getRelativePoint (0.85f, 1.25f), true);
    skin.addColour (0.45, lit (on ? body : dark.interpolatedWith (deep, 0.45f))); g.setGradientFill (skin); g.fillRoundedRectangle (inside, corner - 1.3f);
    juce::Path gloss; gloss.addEllipse (-2.3f, -1.0f, 4.6f, 2.0f);
    g.setColour (juce::Colours::white.withAlpha (on ? 0.85f : 0.3f)); g.fillPath (gloss, juce::AffineTransform::rotation (-0.6f).translated (inside.getRelativePoint (0.24f, 0.2f)));
    g.setColour (on ? deep : soft); g.setFont (font (getButtonText().length() > 1 ? 11.0f : 11.5f)); g.drawText (getButtonText(), area, juce::Justification::centred, false);
}

void Info::paint (juce::Graphics& g)
{
    const auto ring = getLocalBounds().toFloat().reduced (3.5f); const auto c = ring.getCentre();
    g.setColour (note.isVisible() ? deep : dark); g.drawEllipse (ring, 1.3f);
    g.fillEllipse (juce::Rectangle<float> (1.9f, 1.9f).withCentre (c.translated (0, -2.7f))); g.fillRoundedRectangle (juce::Rectangle<float> (1.6f, 4.6f).withCentre (c.translated (0, 1.3f)), 0.8f);
}

void Note::paint (juce::Graphics& g)
{
    juce::AttributedString text; text.setLineSpacing (3); text.append (words(), font (12.5f), deep);
    juce::TextLayout layout; layout.createLayout (text, (float) getWidth() - 36);
    const float height = layout.getHeight() + 24;
    const auto box = juce::Rectangle<float> (4, standing ? (float) getHeight() - height - 5 : 4, (float) getWidth() - 8, height);
    g.setColour (dark.withAlpha (0.25f)); g.fillRoundedRectangle (box.translated (-2, 3), 15);
    g.setColour (juce::Colour (0xfffff3f8)); g.fillRoundedRectangle (box, 15);
    g.setColour (deep); g.drawRoundedRectangle (box, 15, 1.6f);
    layout.draw (g, { box.getX() + 14, box.getY() + 12, box.getWidth() - 28, layout.getHeight() + 4 });
}

//==============================================================================
Page::Page (SuckyProcessor& p) : proc (p), attachment (p.apvts, ParamIDs::suck, dial),
    leftOn (p.apvts, ParamIDs::parts[0], left), midOn (p.apvts, ParamIDs::parts[1], mid), rightOn (p.apvts, ParamIDs::parts[2], right), matchOn (p.apvts, ParamIDs::match, match)
{
    pinch.load (juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize));
    dial.onValueChange = [this] { repaint (200, 464, 100, 26); };
    addAndMakeVisible (dial); dial.setBounds (170, 316, 160, 150);
    dial.movedByHand = [this]
    {
        if (! code.moved ((float) dial.getValue(), juce::Time::getMillisecondCounterHiRes() * 0.001) || isPlaying()) return;
        Secret::setFound(); proc.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withParameterInfoChanged (true)); playScene();
    };
    int x = 408; for (auto* b : { &left, &mid, &right }) { addChildComponent (b); b->setBounds (x, 423, 20, 20); x += 19; }
    addAndMakeVisible (match); match.setBounds (40, 417, 26, 26); match.setTitle ("Gain Match");
    addChildComponent (matchNote); matchNote.setBounds (4, 250, 170, 164); match.hover = [this] (bool on) { matchNote.show (on); };
    matchNote.words = [] { return juce::String ("Gain Match keeps the volume the same as you turn up the suck."); };
    info.note.words = []
    {
        juce::String s ("Sucky pulls up the quiet parts of your sound, then ducks out of the way when a hit lands. Turn it up for more suck.");
        if (Secret::isFound()) s << "\n\nL, M and R choose where the suck happens: left, middle or right. Click one off and that part plays without it.";
        return s;
    };
    left.setTitle ("Left"); mid.setTitle ("Mid"); right.setTitle ("Right");
    addAndMakeVisible (info); info.setBounds (475, 7, 18, 18); addChildComponent (info.note); info.note.setBounds (226, 26, 266, 200);
    if (Secret::isFound()) showBoxes();
    setOpaque (true); setSize (side, side); settle();
    startTimerHz (60);
}

void Page::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    step ((float) juce::jlimit (0.0, 0.05, (now - last) * 0.001)); last = now;
}

void Page::showBoxes()
{
    for (auto* b : { &left, &mid, &right }) { b->setTransform ({}); b->setVisible (proc.getTotalNumOutputChannels() > 1); }
}

void Page::playScene()
{
    for (auto* b : { &left, &mid, &right }) b->setVisible (false);
    scene = 0; dial.locked = true;
}

// Turns the dial from where it is to 0, and tells the host as if it were done by hand.
void Page::turnBack (float along)
{
    auto* param = proc.apvts.getParameter (ParamIDs::suck);
    if (! turning) { if (along <= 0 || along >= 1) return; turning = true; turnedFrom = (float) dial.getValue(); param->beginChangeGesture(); }
    const float u = std::min (1.0f, along), left = (1 - u) * (1 - u) * (1 + 2 * u);
    dial.setValue (turnedFrom * left, juce::sendNotificationSync);
    if (u >= 1) { param->endChangeGesture(); turning = false; }
}

void Page::stepScene (float seconds)
{
    constexpr float gone = 0.75f, back = gone + 1, spit = back + 0.1f, flight = 0.78f, fall = 1700, over = back + 2.8f;
    scene += seconds;
    if (scene < gone) { const float t = scene / gone; at = 1 + 0.5f * t * t; logoSize = 1 - t * t * t; }
    else if (scene < back) logoSize = 0;
    else { const float t = scene - back; at = std::max (-0.25f, std::exp (-t * 3.4f) * std::cos (t * 14)); logoSize = 1 - std::exp (-t * 10) * std::cos (t * 9); }

    if (turning || (scene > back && scene < back + 0.3f)) turnBack ((scene - back) / 0.5f);

    const auto mouth = logoArea.getCentre();
    float t = scene - spit;
    for (auto* b : { &right, &mid, &left })             // the one with the longest way goes first
    {
        const auto home = b->getBounds().toFloat().getCentre(); auto place = home; float size = 1, squash = 0;
        if (t < flight)
        {   // Thrown up and over, landing exactly at home.
            const float u = juce::jlimit (0.0f, 1.0f, t / flight), lift = 0.5f * fall * flight * flight;
            place = { mouth.x + (home.x - mouth.x) * u, mouth.y + (home.y - mouth.y - lift) * u + lift * u * u };
            size = std::min (1.0f, 0.25f + 1.5f * u);
        }
        else
        {   // Each bounce is lower than the one before.
            float left = t - flight;
            for (float high : { 62.0f, 34.0f, 17.0f, 7.0f, 2.5f })
            {
                const float up = std::sqrt (2 * high * fall), long_ = 2 * up / fall;
                if (left < long_) { place.y -= up * left - 0.5f * fall * left * left; squash = std::min (0.28f, high / 160) * std::max (0.0f, 1 - std::min (left, long_ - left) / 0.045f); break; }
                left -= long_;
            }
        }
        b->setVisible (t > 0 && proc.getTotalNumOutputChannels() > 1);
        // Flatter and wider while it hits the ground, with its bottom staying on it.
        b->setTransform (juce::AffineTransform::scale (size * (1 + squash * 0.7f), size * (1 - squash), home.x, home.y).translated (place.x - home.x, place.y - home.y + squash * 10));
        t -= 0.11f;
    }
    if (scene > over) { scene = -1; logoSize = 1; at = 0; speed = 0; showBoxes(); }
    repaint();
}

void Page::step (float seconds)
{
    if (scene >= 0) { stepScene (seconds); return; }
    if (dial.locked && ! dial.isMouseButtonDown()) dial.locked = false;
    if (Secret::isFound() && ! left.isVisible() && proc.getTotalNumOutputChannels() > 1) showBoxes();      // found in another window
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
    const int full = juce::jlimit (200, 1400, juce::roundToInt (logoArea.getWidth() * pixels)), width = speed == 0 && scene < 0 ? full : std::min (full, 520);
    if (at != drawnAt || width != drawnWidth) { pinch.draw (at, width, logo, shadow); drawnAt = at; drawnWidth = width; }
    const float small = logoArea.getWidth() / (float) width * 8;
    if (logoSize > 0.01f)
    {
        juce::Graphics::ScopedSaveState saved (g);
        if (logoSize != 1) g.addTransform (juce::AffineTransform::scale (logoSize, logoSize, logoArea.getCentreX(), logoArea.getCentreY()));
        g.drawImage (shadow, juce::Rectangle<float> ((float) shadow.getWidth() * small, (float) shadow.getHeight() * small).withPosition (logoArea.getX() - 4 * small, logoArea.getY() - 4 * small + 12));
        g.drawImage (logo, logoArea);
    }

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
