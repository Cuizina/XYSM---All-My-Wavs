#include "PluginEditor.h"
#include "BinaryData.h"

namespace
{
    // Everything below is in pixels of the original artwork (1402 x 1122).

    // Only the dark panel is shown (Tommy: no outer frame, dark gray to the edges).
    constexpr float viewX = 36.0f, viewY = 36.0f, viewW = 1327.0f, viewH = 1028.0f;

    struct KnobSpot { float x, y; };
    constexpr KnobSpot knobCentres[3] = { { 291.0f, 838.0f }, { 697.0f, 839.0f }, { 1106.0f, 838.0f } };

    constexpr int   capRadius    = 84;      // the turning cap sits inside the black gap
    constexpr float ringInner    = 92.0f;   // thin chrome line + gray ring = "the ring"
    constexpr float ringOuter    = 128.0f;
    constexpr float hitRadius    = 128.0f;

    // Preset bar, centred at the top of the panel above the logo.
    constexpr float barW = 442.0f, barH = 62.0f, barX = 701.0f - barW * 0.5f, barY = 50.0f;

    // Area that holds the spray-paint logo (labels inside it are protected by colour).
    constexpr int logoX0 = 110, logoX1 = 1290, logoY0 = 45, logoY1 = 709;

    // Colours sampled from the Layers / Drive / Width words.
    const juce::Colour knobColours[3] = { juce::Colour (220, 34, 242),    // magenta
                                          juce::Colour (26, 250, 250),    // baby blue
                                          juce::Colour (33, 238, 14) };   // neon green

    float smoothstep (float e0, float e1, float x)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (x - e0) / (e1 - e0));
        return t * t * (3.0f - 2.0f * t);
    }

    // How strongly each knob's colour reaches a given column of the logo.
    //  Layers: F and K, fading out across the first R.
    //  Drive:  the first R and the start of the U, fading out over the U and P.
    //  Width:  the last R, fading in from the P.
    void zoneWeights (float x, float w[3])
    {
        w[0] = 1.0f - smoothstep (440.0f, 600.0f, x);
        w[1] = smoothstep (420.0f, 520.0f, x) * (1.0f - smoothstep (780.0f, 960.0f, x));
        w[2] = smoothstep (820.0f, 980.0f, x);
    }

    inline juce::uint8 clampByte (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) (v + 0.5f)); }
}

FkrUprEditor::FkrUprEditor (FkrUprProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    source = juce::ImageFileFormat::loadFrom (BinaryData::design_png, BinaryData::design_pngSize)
                 .convertedToFormat (juce::Image::ARGB);
    cleanRings();
    artwork = source.createCopy();
    buildCaps();

    const char* ids[3] = { ParamIDs::layers, ParamIDs::drive, ParamIDs::width };
    const char* names[3] = { "Layers", "Drive", "Width" };

    for (int i = 0; i < 3; ++i)
    {
        auto& k = knobs[i];
        k.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        k.setMouseDragSensitivity (220);
        k.setTitle (names[i]);
        k.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible (k);
        attachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, ids[i], k);
        k.setDoubleClickReturnValue (true, 0.0);
    }

    addAndMakeVisible (presetBar);
    presetBar.refresh();

    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (viewW / viewH);
        c->setSizeLimits (443, 343, 1327, 1028);
    }
    setSize (664, 514);

    const float v[3] = { 0, 0, 0 };
    renderArtwork (v);
    startTimerHz (30);
}

// The painted rings are a bit blotchy. Rebuild each one as a perfectly round,
// even ring: average the artwork's own shading around the circle (so the
// profile and chrome line stay the same), then add a soft, even sheen
// from above.
void FkrUprEditor::cleanRings()
{
    constexpr float r0 = 87.0f, r1 = 133.0f, step = 0.25f;
    constexpr int bins = (int) ((r1 - r0) / step) + 1;

    juce::Image::BitmapData data (source, juce::Image::BitmapData::readWrite);

    for (const auto& k : knobCentres)
    {
        double sum[bins][3] = {}, count[bins] = {};
        const int x0 = (int) (k.x - r1) - 1, x1 = (int) (k.x + r1) + 1;
        const int y0 = (int) (k.y - r1) - 1, y1 = (int) (k.y + r1) + 1;

        for (int pass = 0; pass < 2; ++pass)
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const float dx = (float) x + 0.5f - k.x, dy = (float) y + 0.5f - k.y;
                    const float r = std::sqrt (dx * dx + dy * dy);
                    if (r < r0 || r > r1)
                        continue;

                    const int b = juce::jlimit (0, bins - 1, (int) ((r - r0) / step));
                    auto* px = reinterpret_cast<juce::PixelARGB*> (data.getPixelPointer (x, y));

                    if (pass == 0)
                    {
                        sum[b][0] += px->getRed(); sum[b][1] += px->getGreen(); sum[b][2] += px->getBlue();
                        count[b] += 1.0;
                        continue;
                    }

                    // Sheen: up to 12% lighter at the top, 12% darker at the bottom.
                    const float light = 1.0f - 0.12f * (dy / r);
                    // Blend in at the inner and outer edges so it meets the panel cleanly.
                    const float w = smoothstep (r0, r0 + 3.0f, r) * (1.0f - smoothstep (r1 - 3.0f, r1, r));
                    const double n = juce::jmax (1.0, count[b]);
                    const float cr = (float) (sum[b][0] / n) * light;
                    const float cg = (float) (sum[b][1] / n) * light;
                    const float cb = (float) (sum[b][2] / n) * light;
                    px->setARGB (255,
                                 clampByte (px->getRed()   + w * (cr - px->getRed())),
                                 clampByte (px->getGreen() + w * (cg - px->getGreen())),
                                 clampByte (px->getBlue()  + w * (cb - px->getBlue())));
                }
    }
}

void FkrUprEditor::buildCaps()
{
    const int size = capRadius * 2 + 2;
    const juce::Image::BitmapData src (source, juce::Image::BitmapData::readOnly);

    for (int i = 0; i < 3; ++i)
    {
        caps[i] = juce::Image (juce::Image::ARGB, size, size, true);
        juce::Image::BitmapData dst (caps[i], juce::Image::BitmapData::writeOnly);

        const float cx = knobCentres[i].x, cy = knobCentres[i].y;
        const int ox = (int) cx - size / 2, oy = (int) cy - size / 2;

        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
            {
                const float dx = (float) (ox + x) + 0.5f - cx;
                const float dy = (float) (oy + y) + 0.5f - cy;
                const float r = std::sqrt (dx * dx + dy * dy);
                const float a = juce::jlimit (0.0f, 1.0f, (float) capRadius - r);

                auto* d = reinterpret_cast<juce::PixelARGB*> (dst.getPixelPointer (x, y));
                if (a <= 0.0f)
                {
                    d->setARGB (0, 0, 0, 0);
                    continue;
                }

                const auto* s = reinterpret_cast<const juce::PixelARGB*> (src.getPixelPointer (ox + x, oy + y));
                d->setARGB (255, s->getRed(), s->getGreen(), s->getBlue());
                d->multiplyAlpha (a);
            }
    }
}

juce::Colour FkrUprEditor::tintAt (int x, const float values[3]) const
{
    float w[3];
    zoneWeights ((float) x + 0.5f, w);

    float total = 0.0f, r = 0.0f, g = 0.0f, b = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        const float wi = w[i] * values[i];
        total += wi;
        r += wi * knobColours[i].getFloatRed();
        g += wi * knobColours[i].getFloatGreen();
        b += wi * knobColours[i].getFloatBlue();
    }

    if (total <= 0.0f)
        return juce::Colours::white;

    const float amt = juce::jmin (1.0f, total);
    r /= total; g /= total; b /= total;
    return juce::Colour::fromFloatRGBA (1.0f + amt * (r - 1.0f),
                                        1.0f + amt * (g - 1.0f),
                                        1.0f + amt * (b - 1.0f), 1.0f);
}

void FkrUprEditor::renderArtwork (const float values[3])
{
    const juce::Image::BitmapData src (source, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData dst (artwork, juce::Image::BitmapData::readWrite);

    // ---- Logo ---------------------------------------------------------------
    struct Tint { float r, g, b, boost; };
    std::vector<Tint> columns ((size_t) (logoX1 - logoX0));
    for (int x = logoX0; x < logoX1; ++x)
    {
        const auto c = tintAt (x, values);
        const float coloured = 1.0f - juce::jmin (c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue());
        columns[(size_t) (x - logoX0)] = { c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue(), 1.0f + 0.18f * coloured };
    }

    for (int y = logoY0; y < logoY1; ++y)
    {
        for (int x = logoX0; x < logoX1; ++x)
        {
            const auto* s = reinterpret_cast<const juce::PixelARGB*> (src.getPixelPointer (x, y));
            auto* d = reinterpret_cast<juce::PixelARGB*> (dst.getPixelPointer (x, y));

            const int sr = s->getRed(), sg = s->getGreen(), sb = s->getBlue();
            const int hi = juce::jmax (sr, sg, sb), lo = juce::jmin (sr, sg, sb);

            // Only the white/gray paint changes; the coloured words stay as drawn.
            const float paint = juce::jlimit (0.0f, 1.0f, (60.0f - (float) (hi - lo)) / 40.0f);
            if (paint <= 0.0f || hi < 28)
            {
                d->setARGB (255, (juce::uint8) sr, (juce::uint8) sg, (juce::uint8) sb);
                continue;
            }

            const auto& t = columns[(size_t) (x - logoX0)];
            const float tr = (float) sr * t.r * t.boost, tg = (float) sg * t.g * t.boost, tb = (float) sb * t.b * t.boost;
            d->setARGB (255,
                        clampByte ((float) sr + paint * (tr - (float) sr)),
                        clampByte ((float) sg + paint * (tg - (float) sg)),
                        clampByte ((float) sb + paint * (tb - (float) sb)));
        }
    }

    // ---- Rings --------------------------------------------------------------
    for (int i = 0; i < 3; ++i)
    {
        const float v = values[i];
        const float cx = knobCentres[i].x, cy = knobCentres[i].y;
        const auto col = knobColours[i];
        const int x0 = (int) (cx - ringOuter) - 2, x1 = (int) (cx + ringOuter) + 2;
        const int y0 = (int) (cy - ringOuter) - 2, y1 = (int) (cy + ringOuter) + 2;

        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x)
            {
                const float dx = (float) x + 0.5f - cx, dy = (float) y + 0.5f - cy;
                const float r = std::sqrt (dx * dx + dy * dy);
                if (r < ringInner - 3.0f || r > ringOuter + 3.0f)
                    continue;

                const auto* s = reinterpret_cast<const juce::PixelARGB*> (src.getPixelPointer (x, y));
                auto* d = reinterpret_cast<juce::PixelARGB*> (dst.getPixelPointer (x, y));

                const float mask = smoothstep (ringInner - 3.0f, ringInner + 1.0f, r)
                                 * (1.0f - smoothstep (ringOuter - 4.0f, ringOuter + 1.0f, r));
                const float t = v * mask;

                const float sr = s->getRed(), sg = s->getGreen(), sb = s->getBlue();
                if (t <= 0.0f)
                {
                    d->setARGB (255, (juce::uint8) sr, (juce::uint8) sg, (juce::uint8) sb);
                    continue;
                }

                // Lit like a lamp: the ring's own shading drives the brightness,
                // the brightest bits go white-hot.
                const float lum = (sr + sg + sb) / 3.0f;
                const float level = juce::jlimit (0.0f, 1.7f, 0.45f + lum / 85.0f);
                const float hot = juce::jlimit (0.0f, 1.0f, (lum - 120.0f) / 120.0f);
                const float lr = juce::jmin (255.0f, col.getRed()   * level) * (1.0f - hot) + 255.0f * hot;
                const float lg = juce::jmin (255.0f, col.getGreen() * level) * (1.0f - hot) + 255.0f * hot;
                const float lb = juce::jmin (255.0f, col.getBlue()  * level) * (1.0f - hot) + 255.0f * hot;

                d->setARGB (255, clampByte (sr + t * (lr - sr)), clampByte (sg + t * (lg - sg)), clampByte (sb + t * (lb - sb)));
            }
    }

    for (int i = 0; i < 3; ++i)
        shownValues[i] = values[i];
}

void FkrUprEditor::timerCallback()
{
    const float v[3] = { processor.apvts.getRawParameterValue (ParamIDs::layers)->load(),
                         processor.apvts.getRawParameterValue (ParamIDs::drive)->load(),
                         processor.apvts.getRawParameterValue (ParamIDs::width)->load() };

    bool changed = false;
    for (int i = 0; i < 3; ++i)
        changed = changed || std::abs (v[i] - shownValues[i]) > 0.001f;

    presetBar.refresh();

    if (changed)
    {
        renderArtwork (v);
        repaint();
    }
}

void FkrUprEditor::paint (juce::Graphics& g)
{
    const float scale = (float) getWidth() / viewW;
    const auto toView = juce::AffineTransform::translation (-viewX, -viewY).scaled (scale);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImageTransformed (artwork, toView);

    for (int i = 0; i < 3; ++i)
    {
        const float v = shownValues[i] < 0.0f ? 0.0f : shownValues[i];
        const auto centre = juce::Point<float> (knobCentres[i].x, knobCentres[i].y).transformedBy (toView);

        // Turning cap: 7 o'clock at 0, 5 o'clock at full.
        const float angle = juce::degreesToRadians (-45.0f + 270.0f * v);
        const float half = (float) caps[i].getWidth() * 0.5f;
        g.drawImageTransformed (caps[i], juce::AffineTransform::translation (-half, -half)
                                             .rotated (angle)
                                             .scaled (scale)
                                             .translated (centre));

        // Soft light spilling off the ring.
        if (v > 0.001f)
        {
            const float outer = 150.0f * scale;
            const auto col = knobColours[i];
            juce::ColourGradient glow (col.withAlpha (0.0f), centre, col.withAlpha (0.0f), centre.translated (outer, 0.0f), true);
            glow.clearColours();
            glow.addColour (0.0,  col.withAlpha (0.0f));
            glow.addColour (0.70, col.withAlpha (0.0f));
            glow.addColour (0.84, col.withAlpha (0.42f * v));
            glow.addColour (1.0,  col.withAlpha (0.0f));
            g.setGradientFill (glow);
            g.fillEllipse (juce::Rectangle<float> (outer * 2.0f, outer * 2.0f).withCentre (centre));
        }
    }
}

void FkrUprEditor::resized()
{
    const float scale = (float) getWidth() / viewW;
    const auto toView = juce::AffineTransform::translation (-viewX, -viewY).scaled (scale);
    presetBar.setBounds (juce::Rectangle<float> (barX, barY, barW, barH).transformedBy (toView).toNearestInt());
    for (int i = 0; i < 3; ++i)
    {
        const float d = hitRadius * 2.0f * scale;
        knobs[i].setBounds (juce::Rectangle<float> (d, d)
                                .withCentre (juce::Point<float> (knobCentres[i].x, knobCentres[i].y).transformedBy (toView))
                                .toNearestInt());
    }
}

// ---- Preset bar -------------------------------------------------------------

juce::String FkrUprEditor::PresetBar::currentText() const
{
    auto text = proc.getProgramName (proc.getCurrentProgram());
    return proc.presetIsModified() ? text + " *" : text;
}

void FkrUprEditor::PresetBar::refresh()
{
    const auto text = currentText();
    if (text != shownText)
    {
        shownText = text;
        repaint();
    }
}

void FkrUprEditor::PresetBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float h = r.getHeight();
    const float corner = h * 0.28f;

    g.setColour (juce::Colour (0xff141414));
    g.fillRoundedRectangle (r, corner);
    g.setColour (juce::Colour (0xff3a3a3a));
    g.drawRoundedRectangle (r, corner, juce::jmax (1.0f, h * 0.03f));

    // Arrows
    auto left = r.removeFromLeft (h);
    auto right = r.removeFromRight (h);
    g.setColour (juce::Colour (0xff2a2a2a));
    g.drawVerticalLine ((int) left.getRight(), r.getY() + h * 0.2f, r.getBottom() - h * 0.2f);
    g.drawVerticalLine ((int) right.getX(), r.getY() + h * 0.2f, r.getBottom() - h * 0.2f);

    auto triangle = [] (juce::Rectangle<float> area, bool pointsLeft)
    {
        const auto c = area.getCentre();
        const float s = area.getHeight() * 0.16f;
        juce::Path p;
        if (pointsLeft) p.addTriangle (c.x + s * 0.7f, c.y - s, c.x + s * 0.7f, c.y + s, c.x - s * 0.8f, c.y);
        else            p.addTriangle (c.x - s * 0.7f, c.y - s, c.x - s * 0.7f, c.y + s, c.x + s * 0.8f, c.y);
        return p;
    };
    g.setColour (juce::Colour (0xff9a9a9a));
    g.fillPath (triangle (left, true));
    g.fillPath (triangle (right, false));

    // Name
    g.setColour (juce::Colour (0xffd8d8d8));
    g.setFont (juce::FontOptions (h * 0.42f, juce::Font::bold));
    g.drawFittedText (shownText, r.toNearestInt(), juce::Justification::centred, 1);
}

void FkrUprEditor::PresetBar::mouseDown (const juce::MouseEvent& e)
{
    const float h = (float) getHeight();
    if ((float) e.x < h)                       step (-1);
    else if ((float) e.x > (float) getWidth() - h) step (+1);
    else                                       showMenu();
}

void FkrUprEditor::PresetBar::step (int delta)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
    refresh();
}

void FkrUprEditor::PresetBar::showMenu()
{
    juce::PopupMenu menu;
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        menu.addItem (i + 1, proc.getProgramName (i), true, i == proc.getCurrentProgram());

    juce::Component::SafePointer<PresetBar> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                        [safe] (int result)
                        {
                            if (safe != nullptr && result > 0)
                            {
                                safe->proc.setCurrentProgram (result - 1);
                                safe->refresh();
                            }
                        });
}
