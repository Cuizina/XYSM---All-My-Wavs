#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Layout;

namespace
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    constexpr int rowsPerPixel = 3;           // reel texture detail along the radius

    const char* const knobIds[numKnobs] = { ParamIDs::warm, ParamIDs::color, ParamIDs::rust, ParamIDs::wobble };

    // Sampled from the lit rings in the design.
    const juce::Colour ringColours[numKnobs] = { juce::Colour (255, 62, 40), juce::Colour (38, 160, 240),
                                                 juce::Colour (255, 130, 20), juce::Colour (245, 225, 40) };

    // The path the tape takes, supply reel to take-up reel (visible stretches only).
    struct Stretch { Spot from, to; };
    constexpr Stretch tapePath[] = { { { 497, 566 }, { 524, 650 } }, { { 632, 637 }, { 714, 671 } },
                                     { { 965, 671 }, { 1044, 637 } }, { { 1158, 648 }, { 1181, 566 } } };

    float smoothstep (float e0, float e1, float x)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (x - e0) / (e1 - e0));
        return t * t * (3.0f - 2.0f * t);
    }

    juce::uint8 toByte (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) (v + 0.5f)); }

    juce::Image load (const char* data, int size, juce::Image::PixelFormat format = juce::Image::ARGB)
    {
        // Software images, so pixels can be changed directly on every system.
        return juce::SoftwareImageType().convert (juce::ImageFileFormat::loadFrom (data, (size_t) size)).convertedToFormat (format);
    }

    juce::PixelARGB* pixels (const juce::Image::BitmapData& d, int x, int y)
    {
        return reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y));
    }
}

// ---- Reels ------------------------------------------------------------------

ReelWindow::ReelWindow (const juce::Image& panelImage)
{
    setOpaque (true);
    setInterceptsMouseClicks (false, false);

    base = juce::Image (juce::Image::ARGB, windowW, windowH, false, juce::SoftwareImageType());
    {
        const juce::Image::BitmapData src (panelImage, windowX, windowY, windowW, windowH);
        juce::Image::BitmapData dst (base, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < windowH; ++y)
            std::copy_n (pixels (src, 0, y), windowW, pixels (dst, 0, y));
    }
    picture = base.createCopy();

    const auto polar = load (BinaryData::reels_png, BinaryData::reels_pngSize);
    const juce::Image::BitmapData tex (polar, juce::Image::BitmapData::readOnly);
    angles = polar.getWidth();
    const int rows = polar.getHeight() / 2;

    for (int i = 0; i < 2; ++i)
    {
        texture[i].resize ((size_t) (reelRadius * rowsPerPixel * angles));
        for (int row = 0; row < reelRadius * rowsPerPixel; ++row)
        {
            const int r0 = row / rowsPerPixel;
            const juce::uint32 f = (juce::uint32) (row % rowsPerPixel);
            for (int a = 0; a < angles; ++a)
            {
                const juce::uint32 p = pixels (tex, a, i * rows + r0)->getGreen();
                const juce::uint32 q = pixels (tex, a, i * rows + juce::jmin (rows - 1, r0 + 1))->getGreen();
                texture[i][(size_t) (row * angles + a)] = (juce::uint8) ((p * (rowsPerPixel - f) + q * f) / rowsPerPixel);
            }
        }

        for (int y = reelTop - windowY; y < windowH; ++y)
            for (int x = 0; x < windowW; ++x)
            {
                const float dx = (float) (x + windowX) - reelCentre[i].x, dy = (float) (y + windowY) - reelCentre[i].y;
                const float r = std::sqrt (dx * dx + dy * dy);
                const float edge = juce::jlimit (0.0f, 1.0f, (float) reelRadius - r);
                if (edge <= 0.0f)
                    continue;
                const float turnPos = std::atan2 (dy, dx) / twoPi + 1.0f;
                dots[i].push_back ({ y * windowW + x,
                                     juce::jmin (reelRadius * rowsPerPixel - 1, (int) (r * rowsPerPixel + 0.5f)) * angles,
                                     (juce::uint16) ((int) (turnPos * (float) angles + 0.5f) % angles),
                                     (juce::uint16) toByte (edge * 255.0f) });
            }
    }
    render();
}

bool ReelWindow::advance (float seconds, bool running, float wobble)
{
    // The motor takes a moment to get going and a little longer to stop.
    const float want = running ? 1.0f : 0.0f;
    speed += (1.0f - std::exp (-seconds / (running ? 0.25f : 0.35f))) * (want - speed);
    if (! running && speed < 0.01f)
    {
        const bool wasMoving = speed > 0.0f;
        speed = 0.0f;
        return wasMoving;
    }

    motor += seconds;
    const float uneven = 1.0f + 0.45f * wobble * (0.7f * std::sin (twoPi * 0.55f * motor) + 0.3f * std::sin (twoPi * 1.31f * motor));
    const float step = seconds * speed * uneven;

    // Both reels turn anticlockwise, as on a real deck.
    turn[0] = std::fmod (turn[0] + 0.42f * step, 1.0f);
    turn[1] = std::fmod (turn[1] + 0.48f * step, 1.0f);
    tapePosition = std::fmod (tapePosition + 260.0f * step, 1.0e4f);
    return true;
}

void ReelWindow::render()
{
    {
        const juce::Image::BitmapData src (base, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dst (picture, juce::Image::BitmapData::readWrite);
        const auto* in = pixels (src, 0, 0);
        auto* out = pixels (dst, 0, 0);
        jassert (src.lineStride == windowW * 4 && dst.lineStride == windowW * 4);

        for (int i = 0; i < 2; ++i)
        {
            const int offset = (int) (turn[i] * (float) angles);
            const auto* tex = texture[i].data();
            for (const auto& d : dots[i])
            {
                int a = d.angle + offset;
                if (a >= angles) a -= angles;

                // still light x turning texture, where 128 means "as it is"
                juce::uint32 m = tex[d.row + a];
                if (d.edge < 255) m = (m * d.edge + 128u * (255u - d.edge)) / 255u;
                const auto& s = in[d.target];
                auto lit = [m] (juce::uint32 light) { return (juce::uint8) juce::jmin (255u, (light * m) >> 7); };
                out[d.target].setARGB (255, lit (s.getRed()), lit (s.getGreen()), lit (s.getBlue()));
            }
        }

        // Clean slate for the tape below the reels.
        const int top = 562 - windowY;
        for (const auto& s : tapePath)
        {
            const int x0 = (int) juce::jmin (s.from.x, s.to.x) - windowX - 5, x1 = (int) juce::jmax (s.from.x, s.to.x) - windowX + 5;
            const int y0 = juce::jmax (top, (int) juce::jmin (s.from.y, s.to.y) - windowY - 5), y1 = (int) juce::jmax (s.from.y, s.to.y) - windowY + 5;
            for (int y = y0; y < y1; ++y)
                std::copy (in + y * windowW + x0, in + y * windowW + x1, out + y * windowW + x0);
        }
    }

    // Glints and scuffs riding along the tape.
    juce::Graphics g (picture);
    constexpr float spacing = 31.0f;
    float along = 0.0f;
    for (const auto& s : tapePath)
    {
        const juce::Point<float> a (s.from.x - (float) windowX, s.from.y - (float) windowY), b (s.to.x - (float) windowX, s.to.y - (float) windowY);
        const float length = a.getDistanceFrom (b);
        const auto unit = (b - a) / length;
        for (float p = std::fmod (tapePosition + along, spacing) - spacing; p < length; p += spacing)
        {
            auto dash = [&] (float start, float len, juce::Colour c)
            {
                const float p0 = juce::jmax (0.0f, start), p1 = juce::jmin (length, start + len);
                if (p1 > p0)
                {
                    g.setColour (c);
                    g.drawLine (juce::Line<float> (a + unit * p0, a + unit * p1), 1.8f);
                }
            };
            dash (p, 9.0f, juce::Colour (255, 190, 130).withAlpha (0.42f));
            dash (p + 15.0f, 7.0f, juce::Colours::black.withAlpha (0.38f));
        }
        along += length;
    }
}

void ReelWindow::paint (juce::Graphics& g)
{
    // Line up with the artwork underneath, whatever pixel this component starts on.
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    g.drawImageTransformed (picture, juce::AffineTransform::translation ((float) windowX - viewX, (float) windowY - viewY)
                                         .scaled (scale)
                                         .translated ((float) -getX(), (float) -getY()));
}

// ---- Editor -----------------------------------------------------------------

TapeShtEditor::TapeShtEditor (TapeShtProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    setOpaque (true);

    panel  = load (BinaryData::panel_png,  BinaryData::panel_pngSize);
    rings  = load (BinaryData::rings_png,  BinaryData::rings_pngSize);
    caps   = load (BinaryData::caps_png,   BinaryData::caps_pngSize);
    handle = load (BinaryData::slider_png, BinaryData::slider_pngSize);
    face = panel.createCopy();
    std::fill (std::begin (shown), std::end (shown), 99.0f);

    reels = std::make_unique<ReelWindow> (panel);
    addAndMakeVisible (*reels);

    look.setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xff161616));
    look.setColour (juce::BubbleComponent::outlineColourId, juce::Colour (0xff4a4038));
    look.setColour (juce::TooltipWindow::textColourId, juce::Colour (0xffd8d0c8));

    auto setUp = [this] (HiddenSlider& s, const char* id, std::unique_ptr<SliderAttachment>& attachment)
    {
        s.setLookAndFeel (&look);
        s.setTitle (processor.apvts.getParameter (id)->getName (64));
        s.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        s.setPopupDisplayEnabled (true, false, this);
        addAndMakeVisible (s);
        attachment = std::make_unique<SliderAttachment> (processor.apvts, id, s);
        s.setDoubleClickReturnValue (true, 0.0);
    };

    for (int i = 0; i < numKnobs; ++i)
    {
        knobs[i].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knobs[i].setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        knobs[i].setMouseDragSensitivity (220);
        setUp (knobs[i], knobIds[i], attachments[i]);
    }
    aggression.setSliderStyle (juce::Slider::LinearHorizontal);
    setUp (aggression, ParamIDs::aggression, attachments[numKnobs]);

    for (int i = 0; i < 3; ++i)
    {
        words[i].setMouseCursor (juce::MouseCursor::PointingHandCursor);
        words[i].onClick = [this, i]
        {
            if (auto* mode = processor.apvts.getParameter (ParamIDs::wobbleMode))
            {
                mode->beginChangeGesture();
                mode->setValueNotifyingHost (mode->convertTo0to1 ((float) i));
                mode->endChangeGesture();
            }
        };
        addAndMakeVisible (words[i]);
    }

    refresh();

    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (viewW / viewH);
        c->setSizeLimits (560, juce::roundToInt (560.0f * viewH / viewW), 1598, 909);
    }
    setSize (880, juce::roundToInt (880.0f * viewH / viewW));

    lastTick = juce::Time::getMillisecondCounter();
    startTimerHz (30);
}

TapeShtEditor::~TapeShtEditor()
{
    stopTimer();
    for (auto& k : knobs) k.setLookAndFeel (nullptr);
    aggression.setLookAndFeel (nullptr);
}

void TapeShtEditor::timerCallback()
{
    refresh();

    const auto now = juce::Time::getMillisecondCounter();
    const float seconds = juce::jmin (0.1f, (float) (now - lastTick) * 0.001f);
    lastTick = now;

    // Some hosts simply stop sending audio when the song stops.
    const auto blocks = processor.getBlockCount();
    if (blocks != lastBlockCount)
    {
        lastBlockCount = blocks;
        lastBlockTime = now;
    }
    const bool running = processor.isSongPlaying() && blocks != 0 && now - lastBlockTime < 300;

    if (reels->advance (seconds, running, processor.apvts.getRawParameterValue (ParamIDs::wobble)->load()))
    {
        reels->render();
        reels->repaint();
    }
}

void TapeShtEditor::refresh()
{
    for (int i = 0; i < numKnobs; ++i)
    {
        const float v = processor.apvts.getRawParameterValue (knobIds[i])->load();
        if (std::abs (v - shown[i]) > 0.0005f)
        {
            shown[i] = v;
            drawKnob (i, v);
            if (i == numKnobs - 1)
                shownMode = -1;             // the words sit partly on this ring's glow
        }
    }

    const int mode = juce::roundToInt (processor.apvts.getRawParameterValue (ParamIDs::wobbleMode)->load());
    if (mode != shownMode)
    {
        shownMode = mode;
        drawModeWords (mode);
    }

    const float a = processor.apvts.getRawParameterValue (ParamIDs::aggression)->load();
    if (std::abs (a - shown[numKnobs]) > 0.0005f)
    {
        shown[numKnobs] = a;
        drawSlider (a);
    }
}

// Redraws one knob: its light, then the turned cap on top.
void TapeShtEditor::drawKnob (int index, float value)
{
    const bool twoWay = index == 1;                 // Color: dark <- middle -> bright
    const float amount = std::abs (value);
    const float turned = twoWay ? 0.5f * value : value - 0.5f;     // -0.5 .. 0.5 of the knob's travel

    const int x0 = (int) ringCentre[index].x - ringCrop / 2, y0 = (int) ringCentre[index].y - ringCrop / 2;
    const auto colour = ringColours[index];
    const float brightness = 0.5f + 0.5f * amount;

    {
        const juce::Image::BitmapData still (panel, x0, y0, ringCrop, ringCrop);
        const juce::Image::BitmapData lit (rings, index * ringCrop, 0, ringCrop, ringCrop);
        const juce::Image::BitmapData cap (caps, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData out (face, x0, y0, ringCrop, ringCrop, juce::Image::BitmapData::readWrite);
        const int capRows = caps.getHeight() / numKnobs;
        const float capAngles = (float) caps.getWidth();

        for (int y = 0; y < ringCrop; ++y)
            for (int x = 0; x < ringCrop; ++x)
            {
                const auto& s = *pixels (still, x, y);
                float r = s.getRed(), g = s.getGreen(), b = s.getBlue();

                const float cx = (float) (x + x0) - capCentre[index].x, cy = (float) (y + y0) - capCentre[index].y;
                const float cr = std::sqrt (cx * cx + cy * cy);

                if (cr < (float) capRadius)
                {
                    float a = (std::atan2 (cy, cx) / twoPi - turned * 0.75f + 2.0f) * capAngles;
                    a = std::fmod (a, capAngles);
                    const int a0 = (int) a % caps.getWidth(), a1 = (a0 + 1) % caps.getWidth();
                    const int r0 = (int) cr;
                    const float fa = a - std::floor (a), fr = cr - (float) r0;
                    const float edge = juce::jmin (1.0f, (float) capRadius - cr);
                    const auto* p00 = pixels (cap, a0, index * capRows + r0);
                    const auto* p01 = pixels (cap, a1, index * capRows + r0);
                    const auto* p10 = pixels (cap, a0, index * capRows + r0 + 1);
                    const auto* p11 = pixels (cap, a1, index * capRows + r0 + 1);
                    auto apply = [&] (float light, float v00, float v01, float v10, float v11)
                    {
                        const float t = (v00 + fa * (v01 - v00)) * (1.0f - fr) + (v10 + fa * (v11 - v10)) * fr;
                        return light * (1.0f + edge * (t / 128.0f - 1.0f));
                    };
                    r = apply (r, p00->getRed(),   p01->getRed(),   p10->getRed(),   p11->getRed());
                    g = apply (g, p00->getGreen(), p01->getGreen(), p10->getGreen(), p11->getGreen());
                    b = apply (b, p00->getBlue(),  p01->getBlue(),  p10->getBlue(),  p11->getBlue());
                }
                else if (amount > 0.0f)
                {
                    const float dx = (float) (x + x0) - ringCentre[index].x, dy = (float) (y + y0) - ringCentre[index].y;
                    const float rr = std::sqrt (dx * dx + dy * dy);
                    const float off = std::abs (rr - ringRadius[index]);

                    // How far round the light has reached, in degrees. One-way knobs fill
                    // clockwise from the bottom; Color fills from the top to either side.
                    const float fromTop = juce::radiansToDegrees (std::atan2 (dx, -dy));      // -180 .. 180, clockwise
                    const float at = twoWay ? fromTop * (value < 0 ? -1.0f : 1.0f) : fromTop + 180.0f;
                    const float reach = amount * (twoWay ? 180.0f : 360.0f);
                    const float soft = 5.0f + 14.0f * smoothstep (3.0f, 20.0f, off);
                    float on = smoothstep (at - soft, at + soft, reach * (1.0f + soft / 180.0f));
                    if (twoWay)
                        on *= smoothstep (-soft, soft, at) * (1.0f - smoothstep (180.0f - soft, 180.0f + soft * 0.3f, at));
                    else
                        on *= smoothstep (-soft * 0.5f, soft * 0.5f, at) + smoothstep (360.0f - soft, 360.0f, reach) * (1.0f - smoothstep (0.0f, soft * 0.5f, at));
                    on = juce::jmin (1.0f, on);

                    const float zone = smoothstep (63.0f, 67.0f, cr) * (1.0f - smoothstep (112.0f, 120.0f, rr));
                    const float m = on * zone;
                    if (m > 0.0f)
                    {
                        const auto& l = *pixels (lit, x, y);
                        const float gain = brightness * (1.0f + 0.25f * amount);
                        const float glow = amount * (0.55f * std::exp (-off * off / 30.0f) + 0.26f * std::exp (-off / 11.0f));
                        auto mixIn = [&] (float dark, float bright, float tint)
                        {
                            const float v = dark + m * (juce::jmax (dark * 0.8f, bright * gain) - dark);
                            return v + (255.0f - v) * m * glow * tint / 255.0f;
                        };
                        r = mixIn (r, l.getRed(), colour.getRed());
                        g = mixIn (g, l.getGreen(), colour.getGreen());
                        b = mixIn (b, l.getBlue(), colour.getBlue());
                    }
                }
                pixels (out, x, y)->setARGB (255, toByte (r), toByte (g), toByte (b));
            }
    }

    // The orange pointer.
    juce::Graphics g (face);
    const auto spin = juce::AffineTransform::rotation (turned * twoPi * 0.75f)
                          .translated (capCentre[index].x + 0.5f, capCentre[index].y + 0.5f);
    juce::Path mark, shade;
    shade.addRoundedRectangle (-3.2f, -56.5f, 6.4f, 31.5f, 3.0f);
    mark.addRoundedRectangle (-2.2f, -55.5f, 4.4f, 29.5f, 2.0f);
    g.setColour (juce::Colour (40, 14, 4).withAlpha (0.55f));
    g.fillPath (shade, spin);
    g.setColour (juce::Colour (232, 92, 22));
    g.fillPath (mark, spin);

    repaintArt ({ x0, y0, ringCrop, ringCrop });
}

void TapeShtEditor::drawSlider (float value)
{
    const juce::Rectangle<int> area ((int) slotX0 - 40, 815, (int) (slotX1 - slotX0) + 80, 84);
    juce::Graphics g (face);
    g.drawImage (panel, area.getX(), area.getY(), area.getWidth(), area.getHeight(),
                 area.getX(), area.getY(), area.getWidth(), area.getHeight());

    const float x = slotX0 + value * (slotX1 - slotX0);
    for (int i = 0; i < 6; ++i)      // soft shadow
    {
        g.setColour (juce::Colours::black.withAlpha (0.10f));
        g.fillRoundedRectangle (juce::Rectangle<float> (36.0f + (float) i * 2.0f, 60.0f + (float) i * 2.0f).withCentre ({ x, slotY + 4.0f }), 13.0f);
    }
    g.setOpacity (1.0f);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImageTransformed (handle, juce::AffineTransform::translation (-handleX, -handleY).scaled (handleScale).translated (x, slotY));
    repaintArt (area);
}

void TapeShtEditor::drawModeWords (int selected)
{
    // Repaint the ring first: it puts back the plain words.
    drawKnob (numKnobs - 1, shown[numKnobs - 1]);

    const juce::Image::BitmapData still (panel, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData out (face, juce::Image::BitmapData::readWrite);

    for (int i = 0; i < 3; ++i)
    {
        const auto& w = modeWords[i];
        for (int y = (int) w.y; y < (int) (w.y + w.h); ++y)
            for (int x = (int) w.x; x < (int) (w.x + w.w); ++x)
            {
                const auto& s = *pixels (still, x, y);
                const float level = (s.getRed() + s.getGreen() + s.getBlue()) / 3.0f;
                const float dx = (float) x - ringCentre[3].x, dy = (float) y - ringCentre[3].y;
                const float clear = smoothstep (91.0f, 93.0f, std::sqrt (dx * dx + dy * dy));   // not the ring itself
                const float ink = clear * smoothstep (48.0f, 92.0f, level);
                auto& d = *pixels (out, x, y);
                const auto word = i == selected ? juce::Colour (250, 226, 60) : juce::Colour (s.getRed(), s.getGreen(), s.getBlue());
                auto mix = [ink] (float under, float over) { return toByte (under + ink * (over - under)); };
                d.setARGB (255, mix (d.getRed(), word.getRed()), mix (d.getGreen(), word.getGreen()), mix (d.getBlue(), word.getBlue()));
            }
        repaintArt (juce::Rectangle<float> (w.x, w.y, w.w, w.h).toNearestInt());
    }
}

juce::AffineTransform TapeShtEditor::toView() const
{
    return juce::AffineTransform::translation (-viewX, -viewY).scaled ((float) getWidth() / viewW, (float) getHeight() / viewH);
}

void TapeShtEditor::repaintArt (juce::Rectangle<int> area)
{
    repaint (area.toFloat().transformedBy (toView()).getSmallestIntegerContainer().expanded (1));
}

void TapeShtEditor::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImageTransformed (face, toView());
}

void TapeShtEditor::resized()
{
    const auto view = toView();
    auto place = [&view] (juce::Component& c, juce::Rectangle<float> area) { c.setBounds (area.transformedBy (view).toNearestInt()); };

    // A little inside the picture's own edge, so it always covers the component.
    reels->setScale ((float) getWidth() / viewW);
    reels->setBounds (juce::Rectangle<float> ((float) windowX, (float) windowY, (float) windowW, (float) windowH)
                          .transformedBy (view).reduced (1.5f).toNearestInt());

    for (int i = 0; i < numKnobs; ++i)
        place (knobs[i], juce::Rectangle<float> (180.0f, 176.0f).withCentre ({ ringCentre[i].x, ringCentre[i].y - (i == 3 ? 4.0f : 0.0f) }));

    const float pad = 27.0f;
    place (aggression, { slotX0 - pad, 816.0f, slotX1 - slotX0 + 2.0f * pad, 84.0f });
    for (int i = 0; i < 3; ++i)
        place (words[i], { modeWords[i].x, modeWords[i].y, modeWords[i].w, modeWords[i].h });
}
