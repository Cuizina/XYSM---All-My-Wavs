#include "PluginEditor.h"
#include "BinaryData.h"
#include "SceneData.h"
#include <random>

namespace
{
    // Art pixels: Tommy's artwork (1402 x 1122). Panel pixels: what the window shows
    // (1327 x 1028), the art without its outer frame. Panel = art - 36.
    constexpr float viewX = 36.0f, viewY = 36.0f, viewW = 1327.0f, viewH = 1028.0f;

    // The original knobs, in the knob strip (320 x 320 each, centred).
    constexpr int stripCell = 320;
    constexpr float stripCentre = 160.0f;
    constexpr int capRadius    = 84;
    constexpr float ringInner  = 92.0f;
    constexpr float ringOuter  = 128.0f;

    // How the knobs are shown (approved layout): 76.5% of their size, 45 px higher.
    constexpr float knobScale = 0.765f;
    constexpr int   spriteHalf = 158;                       // the part of each knob that is moved
    const juce::Point<float> knobCentres[3] = { { 255.0f, 757.0f }, { 661.0f, 758.0f }, { 1070.0f, 757.0f } };
    constexpr float hitRadius = 128.0f * knobScale;

    // Preset bar, centred at the top of the panel above the logo.
    constexpr float barW = 442.0f, barH = 62.0f, barX = 665.0f - barW * 0.5f, barY = 14.0f;

    // Area that holds the spray-paint logo, art pixels.
    constexpr int logoX0 = 110, logoX1 = 1290, logoY0 = 45, logoY1 = 709;

    const juce::Colour knobColours[3] = { juce::Colour (220, 34, 242),    // magenta
                                          juce::Colour (26, 250, 250),    // baby blue
                                          juce::Colour (33, 238, 14) };   // neon green
    const juce::Colour formantGray (160, 160, 160);

    float smoothstep (float e0, float e1, float x)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (x - e0) / (e1 - e0));
        return t * t * (3.0f - 2.0f * t);
    }
    float ss (float t) { t = juce::jlimit (0.0f, 1.0f, t); return t * t * (3.0f - 2.0f * t); }
    float ramp (float t, float a, float b) { return juce::jlimit (0.0f, 1.0f, (t - a) / (b - a)); }

    void zoneWeights (float x, float w[3])
    {
        w[0] = 1.0f - smoothstep (440.0f, 600.0f, x);
        w[1] = smoothstep (420.0f, 520.0f, x) * (1.0f - smoothstep (780.0f, 960.0f, x));
        w[2] = smoothstep (820.0f, 980.0f, x);
    }

    inline juce::uint8 clampByte (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) (v + 0.5f)); }

    juce::Image load (const void* data, int size)
    {
        return juce::ImageFileFormat::loadFrom (data, (size_t) size).convertedToFormat (juce::Image::ARGB);
    }

    // ---- Scene timing (seconds), as in the approved video -----------------------------
    constexpr float knobsGoFrom = 1.2f, knobsGoneAt = SceneData::wipeEnd - 0.4f;
    constexpr float popLength = 0.3f;
    constexpr float checkAt = SceneData::typed + 0.45f, checkLength = 0.35f;
    constexpr float barOutAt = checkAt + checkLength + 0.5f, barOutLength = 0.32f;
    constexpr float backAt = barOutAt + barOutLength + 0.1f, backLength = 2.6f;
    constexpr float glideAt = backAt + backLength + 0.1f, glideLength = 3.4f;
    constexpr float sceneEnd = glideAt + glideLength + 0.3f;

    // Formant's handle: left, right, left, middle (0..1 across the track).
    float glide (float t)
    {
        const float u = ramp (t, glideAt, glideAt + glideLength);
        if (u <= 0.0f || u >= 1.0f) return 0.5f;
        const float keys[] = { 0.5f, 0.22f, 0.78f, 0.22f, 0.5f };
        const float x = u * 4.0f;
        const int i = juce::jmin (3, (int) x);
        return keys[i] + (keys[i + 1] - keys[i]) * ss (x - (float) i);
    }
}

// ---- The scene's pictures, made at the window's own size when it starts ------------------
struct FkrUprEditor::Scene
{
    float t = 0.0f;
    float detail = 1.0f;            // face pixels per panel pixel
    int width = 0;
    juce::Image base, logo, logoNow, knobs;
    std::vector<float> wiped;       // how much of each face pixel is wiped (logo rows only)
    // Wipe events by millisecond: face pixel and how much it loses.
    std::vector<int> bucketStart;
    std::vector<std::pair<int, float>> events;
    int doneMs = -1;
    int logoH = 0, knobsTop = 0;
};

FkrUprEditor::FkrUprEditor (FkrUprProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    source = load (BinaryData::panel_png, BinaryData::panel_pngSize);
    knobStrip = load (BinaryData::knobs_png, BinaryData::knobs_pngSize);
    labels = load (BinaryData::labels_png, BinaryData::labels_pngSize);
    formantArt = load (BinaryData::formant_png, BinaryData::formant_pngSize);
    thumb = load (BinaryData::thumb_png, BinaryData::thumb_pngSize);
    cleanRings();
    artwork = source.createCopy();
    knobTinted = knobStrip.createCopy();
    buildCaps();

    // Each knob's edge fades out softly (as the approved picture was made).
    const int n = spriteHalf * 2;
    spriteMask.resize ((size_t) (n * n));
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
        {
            const float dx = (float) x + 0.5f - (float) spriteHalf, dy = (float) y + 0.5f - (float) spriteHalf;
            const float r = std::sqrt (dx * dx + dy * dy);
            spriteMask[(size_t) (y * n + x)] = 0.5f * (float) std::erfc ((r - (float) (spriteHalf - 13)) / (5.0f * 1.41421356f));
        }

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

    formantFader.setTitle ("Formant");
    formantFader.setSliderSnapsToMousePosition (false);
    formantFader.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    formantFader.setDoubleClickReturnValue (true, 0.0);
    formantAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, ParamIDs::formant, formantFader);
    addChildComponent (formantFader);
    formantFader.setVisible (processor.formantIsFound());

    addAndMakeVisible (presetBar);
    presetBar.refresh();
    cover.onClick = [this] { if (scene != nullptr) finishScene(); };
    addChildComponent (cover);

    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (viewW / viewH);
        c->setSizeLimits (443, 343, 1327, 1028);
    }
    setSize (664, 514);

    float v[3];
    readValues (v);
    renderArtwork (v);
    lastTick = juce::Time::getMillisecondCounter();
    startTimerHz (30);
}

FkrUprEditor::~FkrUprEditor()
{
    stopTimer();
}

void FkrUprEditor::readValues (float v[3]) const
{
    v[0] = processor.apvts.getRawParameterValue (ParamIDs::layers)->load();
    v[1] = processor.apvts.getRawParameterValue (ParamIDs::drive)->load();
    v[2] = processor.apvts.getRawParameterValue (ParamIDs::width)->load();
}

bool FkrUprEditor::showsFormant() const { return processor.formantIsFound() && scene == nullptr; }

// The painted rings are a bit blotchy: rebuild each as a perfectly round, even ring.
void FkrUprEditor::cleanRings()
{
    constexpr float r0 = 87.0f, r1 = 133.0f, step = 0.25f;
    constexpr int bins = (int) ((r1 - r0) / step) + 1;

    juce::Image::BitmapData data (knobStrip, juce::Image::BitmapData::readWrite);

    for (int k = 0; k < 3; ++k)
    {
        const float kx = (float) (k * stripCell) + stripCentre, ky = stripCentre;
        double sum[bins][3] = {}, count[bins] = {};
        const int x0 = (int) (kx - r1) - 1, x1 = (int) (kx + r1) + 1;
        const int y0 = (int) (ky - r1) - 1, y1 = (int) (ky + r1) + 1;

        for (int pass = 0; pass < 2; ++pass)
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x)
                {
                    const float dx = (float) x + 0.5f - kx, dy = (float) y + 0.5f - ky;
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

                    const float light = 1.0f - 0.12f * (dy / r);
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
    const juce::Image::BitmapData src (knobStrip, juce::Image::BitmapData::readOnly);

    for (int i = 0; i < 3; ++i)
    {
        caps[i] = juce::Image (juce::Image::ARGB, size, size, true);
        juce::Image::BitmapData dst (caps[i], juce::Image::BitmapData::writeOnly);

        const float cx = (float) (i * stripCell) + stripCentre, cy = stripCentre;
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
    return juce::Colour::fromFloatRGBA (1.0f + amt * (r - 1.0f), 1.0f + amt * (g - 1.0f), 1.0f + amt * (b - 1.0f), 1.0f);
}

void FkrUprEditor::renderArtwork (const float values[3])
{
    // ---- Logo ---------------------------------------------------------------
    {
        const juce::Image::BitmapData src (source, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dst (artwork, juce::Image::BitmapData::readWrite);

        struct Tint { float r, g, b, boost; };
        std::vector<Tint> columns ((size_t) (logoX1 - logoX0));
        for (int x = logoX0; x < logoX1; ++x)
        {
            const auto c = tintAt (x, values);
            const float coloured = 1.0f - juce::jmin (c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue());
            columns[(size_t) (x - logoX0)] = { c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue(), 1.0f + 0.18f * coloured };
        }

        for (int y = logoY0; y < logoY1; ++y)
            for (int x = logoX0; x < logoX1; ++x)
            {
                const auto* s = reinterpret_cast<const juce::PixelARGB*> (src.getPixelPointer (x, y));
                auto* d = reinterpret_cast<juce::PixelARGB*> (dst.getPixelPointer (x, y));

                const int sr = s->getRed(), sg = s->getGreen(), sb = s->getBlue();
                const int hi = juce::jmax (sr, sg, sb), lo = juce::jmin (sr, sg, sb);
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
    {
        const juce::Image::BitmapData src (knobStrip, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dst (knobTinted, juce::Image::BitmapData::readWrite);

        for (int i = 0; i < 3; ++i)
        {
            const float v = values[i];
            const float cx = (float) (i * stripCell) + stripCentre, cy = stripCentre;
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
                    const float lum = (sr + sg + sb) / 3.0f;
                    const float level = juce::jlimit (0.0f, 1.7f, 0.45f + lum / 85.0f);
                    const float hot = juce::jlimit (0.0f, 1.0f, (lum - 120.0f) / 120.0f);
                    const float lr = juce::jmin (255.0f, col.getRed()   * level) * (1.0f - hot) + 255.0f * hot;
                    const float lg = juce::jmin (255.0f, col.getGreen() * level) * (1.0f - hot) + 255.0f * hot;
                    const float lb = juce::jmin (255.0f, col.getBlue()  * level) * (1.0f - hot) + 255.0f * hot;
                    d->setARGB (255, clampByte (sr + t * (lr - sr)), clampByte (sg + t * (lg - sg)), clampByte (sb + t * (lb - sb)));
                }
        }
    }

    for (int i = 0; i < 3; ++i)
    {
        buildSprite (i, values[i]);
        shownValues[i] = values[i];
    }
}

// One knob as it is shown: its lit ring, the turned cap and the light spilling off the
// ring, with the edge faded so it sits on the panel.
void FkrUprEditor::buildSprite (int i, float v)
{
    const int n = spriteHalf * 2;
    auto& sp = sprites[i];
    if (sp.isNull())
        sp = juce::Image (juce::Image::ARGB, n, n, true);

    {
        juce::Graphics g (sp);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        const int ox = i * stripCell + (int) stripCentre - spriteHalf, oy = (int) stripCentre - spriteHalf;
        g.drawImageAt (knobTinted.getClippedImage ({ ox, oy, n, n }), 0, 0);

        const float c = (float) spriteHalf;
        const float angle = juce::degreesToRadians (-45.0f + 270.0f * v);
        const float half = (float) caps[i].getWidth() * 0.5f;
        g.drawImageTransformed (caps[i], juce::AffineTransform::translation (-half, -half).rotated (angle).translated (c, c));

        if (v > 0.001f)
        {
            const float outer = 150.0f;
            const auto col = knobColours[i];
            juce::ColourGradient glow (col.withAlpha (0.0f), c, c, col.withAlpha (0.0f), c + outer, c, true);
            glow.clearColours();
            glow.addColour (0.0,  col.withAlpha (0.0f));
            glow.addColour (0.70, col.withAlpha (0.0f));
            glow.addColour (0.84, col.withAlpha (0.42f * v));
            glow.addColour (1.0,  col.withAlpha (0.0f));
            g.setGradientFill (glow);
            g.fillEllipse (c - outer, c - outer, outer * 2.0f, outer * 2.0f);
        }
    }

    juce::Image::BitmapData data (sp, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
        {
            auto* px = reinterpret_cast<juce::PixelARGB*> (data.getPixelPointer (x, y));
            px->multiplyAlpha (spriteMask[(size_t) (y * n + x)]);
        }
}

// ---- Drawing ---------------------------------------------------------------------------

void FkrUprEditor::drawKnobs (juce::Graphics& g, float scale)
{
    for (int i = 0; i < 3; ++i)
        g.drawImageTransformed (sprites[i], juce::AffineTransform::translation ((float) -spriteHalf, (float) -spriteHalf)
                                                .scaled (knobScale)
                                                .translated (knobCentres[i])
                                                .scaled (scale));
    g.drawImageTransformed (labels, juce::AffineTransform::translation (0.0f, (float) SceneData::labelsTop).scaled (scale));
}

void FkrUprEditor::drawFace (juce::Graphics& g, float scale, bool withKnobs)
{
    g.drawImageTransformed (artwork, juce::AffineTransform::translation (-viewX, -viewY).scaled (scale));
    if (withKnobs)
        drawKnobs (g, scale);
}

// The gray slider (draw.py): word, ticks and groove are a picture; the fill, its glow and
// the handle move. position: 0 left .. 0.5 middle .. 1 right.
void FkrUprEditor::drawFormant (juce::Graphics& g, float position, float opacity, float scale)
{
    if (opacity <= 0.001f)
        return;
    using namespace SceneData;
    juce::Graphics::ScopedSaveState save (g);
    g.addTransform (juce::AffineTransform::scale (scale));
    g.setOpacity (opacity);
    g.drawImageAt (formantArt, formantX, formantY);

    const float mid = 0.5f * (trackLeft + trackRight);
    const float tx = trackLeft + (trackRight - trackLeft) * position;
    const float fa = juce::jmin (mid, tx), fb = juce::jmax (mid, tx);

    // Faint glow under the fill
    for (int k = 0; k < 6; ++k)
    {
        const float e = (float) k * 2.0f;
        g.setColour (formantGray.withAlpha (0.042f * opacity));
        g.fillRoundedRectangle (fa - e, trackY - 6.0f - e, fb - fa + 2.0f * e, 12.0f + 2.0f * e, 6.0f + e);
    }
    if (fb - fa > 0.3f)
    {
        const float h = trackHeight - 5.0f;
        g.setColour (formantGray.withAlpha (opacity));
        g.fillRoundedRectangle (fa, trackY - h * 0.5f, fb - fa, h, h * 0.5f);
    }
    g.setOpacity (opacity);
    g.drawImageTransformed (thumb, juce::AffineTransform::scale (1.0f / thumbDetail)
                                       .translated (tx - thumbBoxW * 0.5f, trackY - thumbBoxH * 0.5f));
}

void FkrUprEditor::paint (juce::Graphics& g)
{
    screenScale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const float scale = (float) getWidth() / viewW;
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

    if (scene == nullptr || scene->base.isNull())
    {
        drawFace (g, scale, true);
        if (showsFormant())
        {
            const float f = processor.apvts.getRawParameterValue (ParamIDs::formant)->load();
            drawFormant (g, 0.5f * (f + 1.0f), 1.0f, scale);
        }
        return;
    }

    // ---- Scene: pictures already at the window's size, drawn one to one ---------------
    auto& s = *scene;
    const float t = s.t;
    const auto oneToOne = juce::AffineTransform::scale ((float) getWidth() / (float) s.base.getWidth());
    g.drawImageTransformed (s.base, oneToOne);

    // Logo: wiped, then gone, then back
    if (t < SceneData::wipeEnd)
        g.drawImageTransformed (s.logoNow, oneToOne);
    else if (t > backAt)
    {
        g.setOpacity (ss (ramp (t, backAt, backAt + backLength)));
        g.drawImageTransformed (s.logo, oneToOne);
        g.setOpacity (1.0f);
    }

    // Knobs and their names fade away during the wipe and come back with Formant
    const float knobs = t < backAt ? 1.0f - ss (ramp (t, knobsGoFrom, knobsGoneAt)) : ss (ramp (t, backAt, backAt + backLength));
    if (knobs > 0.001f)
    {
        g.setOpacity (knobs);
        g.drawImageTransformed (s.knobs, juce::AffineTransform::translation (0.0f, (float) s.knobsTop).followedBy (oneToOne));
        g.setOpacity (1.0f);
    }

    if (t > backAt)
        drawFormant (g, glide (t), ss (ramp (t, backAt, backAt + backLength)), scale);

    drawSearchBar (g, t, scale);
}

void FkrUprEditor::drawSearchBar (juce::Graphics& g, float t, float scale)
{
    using namespace SceneData;
    if (t < popTime || t >= barOutAt + barOutLength)
        return;

    const float up = ramp (t, popTime, popTime + popLength);
    float size = 0.6f + 0.4f * (1.0f - std::pow (1.0f - up, 3.0f)) + 0.06f * std::sin (juce::MathConstants<float>::pi * up);
    float alpha = juce::jmin (1.0f, up * 2.5f);
    if (t >= barOutAt)
    {
        const float uo = ramp (t, barOutAt, barOutAt + barOutLength);
        size = 1.0f + 0.04f * std::sin (juce::MathConstants<float>::pi * juce::jmin (uo * 2.0f, 1.0f)) - 0.35f * uo * uo * uo;
        alpha = 1.0f - uo * uo * uo;
    }
    if (alpha <= 0.0f || size <= 0.01f)
        return;

    juce::Graphics::ScopedSaveState save (g);
    // Bar pixels: (0, 0) is the top left of the bar's picture, which has a margin for its shadow.
    const float boxW = searchW + 2.0f * searchPad, boxH = searchH + 2.0f * searchPad;
    g.addTransform (juce::AffineTransform::translation (-boxW * 0.5f, -boxH * 0.5f)
                        .scaled (size)
                        .translated (searchCentreX, searchCentreY)
                        .scaled (scale));
    g.setOpacity (alpha);
    g.drawImageTransformed (barArt, juce::AffineTransform::scale (1.0f / searchDetail));

    int letters = 0;
    for (auto lt : letterTime)
        if (t >= lt) ++letters;
    const float textLeft = textX, textTop = searchPad;
    if (letters > 0)
    {
        const float wide = letterRight[letters];
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (juce::Rectangle<float> (textLeft, textTop, wide + 1.0f, searchH).getSmallestIntegerContainer());
        g.setOpacity (alpha);
        g.drawImageTransformed (barText, juce::AffineTransform::scale (1.0f / searchDetail).translated (textLeft, textTop));
    }

    const bool typing = t >= typeStart && t < typed + 0.25f;
    const bool caret = (typing || ((int) ((t - popTime) * 2.2f) % 2) == 0) && t < checkAt;
    if (caret)
    {
        const float cx = textLeft + letterRight[letters] + 3.0f, cy = searchPad + searchH * 0.5f;
        g.setColour (juce::Colour (214, 214, 214).withAlpha (alpha));
        g.fillRect (cx, cy - 15.0f, 2.0f, 30.0f);
    }

    const float green = ss (ramp (t, checkAt, checkAt + checkLength));
    const auto checkPlace = juce::AffineTransform::scale (1.0f / searchDetail)
                             .translated (searchPad + checkX - checkBox * 0.5f, searchPad + searchH * 0.5f - checkBox * 0.5f);
    if (green < 1.0f)
    {
        g.setOpacity (alpha * (1.0f - green));
        g.drawImageTransformed (checkGray, checkPlace);
    }
    if (green > 0.0f)
    {
        g.setOpacity (alpha * green);
        g.drawImageTransformed (checkGreen, checkPlace);
    }
}

void FkrUprEditor::resized()
{
    const float scale = (float) getWidth() / viewW;
    presetBar.setBounds (juce::Rectangle<float> (barX, barY, barW, barH).transformedBy (juce::AffineTransform::scale (scale)).toNearestInt());
    for (int i = 0; i < 3; ++i)
    {
        const float d = hitRadius * 2.0f * scale;
        knobs[i].setBounds (juce::Rectangle<float> (d, d).withCentre (knobCentres[i] * scale).toNearestInt());
    }
    using namespace SceneData;
    formantFader.setBounds (juce::Rectangle<float> (trackLeft - 16.0f, trackY - 28.0f, trackRight - trackLeft + 32.0f, 56.0f)
                                .transformedBy (juce::AffineTransform::scale (scale)).toNearestInt());
    cover.setBounds (getLocalBounds());
}

// ---- Timer, code and scene -------------------------------------------------------------

void FkrUprEditor::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();
    const float seconds = juce::jmin (0.1f, (float) (now - lastTick) * 0.001f);
    lastTick = now;

    presetBar.refresh();

    if (scene != nullptr)
    {
        // A computer that can't keep up plays it slower rather than jumping.
        stepScene (seconds);
        return;
    }

    float v[3];
    readValues (v);

    if (watcher.update ({ v[0], v[1], v[2] }, now * 0.001, juce::Component::isMouseButtonDownAnywhere()))
    {
        startScene();
        return;
    }

    bool changed = false;
    for (int i = 0; i < 3; ++i)
        changed = changed || std::abs (v[i] - shownValues[i]) > 0.001f;
    if (changed)
    {
        renderArtwork (v);
        repaint();
    }

    if (showsFormant())
    {
        if (! formantFader.isVisible())
            formantFader.setVisible (true);
        const float f = processor.apvts.getRawParameterValue (ParamIDs::formant)->load();
        if (std::abs (f - shownFormant) > 0.0005f)
        {
            shownFormant = f;
            const float scale = (float) getWidth() / viewW;
            repaint (juce::Rectangle<float> ((float) SceneData::formantX, (float) SceneData::formantY, 330.0f, 140.0f)
                         .transformedBy (juce::AffineTransform::scale (scale)).getSmallestIntegerContainer().expanded (2));
        }
    }
}

float FkrUprEditor::sceneLength() { return sceneEnd; }

void FkrUprEditor::startScene()
{
    processor.setFormantFound();
    if (barArt.isNull())
    {
        cleanArt  = load (BinaryData::clean_png, BinaryData::clean_pngSize);
        barArt    = load (BinaryData::bar_png, BinaryData::bar_pngSize);
        barText   = load (BinaryData::bartext_png, BinaryData::bartext_pngSize);
        checkGray = load (BinaryData::check_png, BinaryData::check_pngSize);
        checkGreen = load (BinaryData::checkgreen_png, BinaryData::checkgreen_pngSize);

        const auto first  = load (BinaryData::wipe_png, BinaryData::wipe_pngSize);
        const auto second = load (BinaryData::wipe2_png, BinaryData::wipe2_pngSize);
        const int w = first.getWidth(), h = first.getHeight();
        wipeFirst.resize ((size_t) (w * h)); wipeSecond.resize ((size_t) (w * h)); wipeShare.resize ((size_t) (w * h));
        const juce::Image::BitmapData a (first, juce::Image::BitmapData::readOnly), b (second, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const auto pa = a.getPixelColour (x, y), pb = b.getPixelColour (x, y);
                const auto i = (size_t) (y * w + x);
                wipeFirst[i]  = (juce::uint16) (pa.getRed() * 256 + pa.getGreen());
                wipeShare[i]  = pa.getBlue();
                wipeSecond[i] = (juce::uint16) (pb.getRed() * 256 + pb.getGreen());
            }
    }

    // The knobs stay where the code left them.
    float v[3];
    readValues (v);
    renderArtwork (v);

    scene = std::make_unique<Scene>();
    formantFader.setVisible (false);
    cover.setVisible (true);
    cover.toFront (false);
    prepareScene();
    repaint();
}

// Makes the scene's pictures at the window's own size, so drawing them is a plain copy.
void FkrUprEditor::prepareScene()
{
    auto& s = *scene;
    s.detail = juce::jmin (1.0f, (float) getWidth() / viewW * screenScale);
    s.width = getWidth();
    const int W = juce::jmax (1, juce::roundToInt (viewW * s.detail)), H = juce::jmax (1, juce::roundToInt (viewH * s.detail));
    const float d = s.detail;

    auto makeFace = [&] (auto&& draw, bool clear)
    {
        juce::Image img (juce::Image::ARGB, W, H, clear, juce::SoftwareImageType());
        juce::Graphics g (img);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        draw (g);
        return img;
    };

    // Without logo or knobs: the logo area wiped clean, with the panel's fine grain.
    juce::Image cleanPanel = source.createCopy();
    {
        juce::Image::BitmapData dst (cleanPanel, juce::Image::BitmapData::readWrite);
        const juce::Image::BitmapData cl (cleanArt, juce::Image::BitmapData::readOnly);
        std::mt19937 rng (3);
        std::normal_distribution<float> grain (0.0f, 0.6f);
        for (int y = 0; y < cleanArt.getHeight(); ++y)
            for (int x = 0; x < cleanArt.getWidth(); ++x)
            {
                const auto c = cl.getPixelColour (x, y);
                const float n = grain (rng);
                auto* p = reinterpret_cast<juce::PixelARGB*> (dst.getPixelPointer (x + (int) viewX, y + (int) viewY));
                p->setARGB (255, clampByte (c.getRed() + n), clampByte (c.getGreen() + n), clampByte (c.getBlue() + n));
            }
    }
    s.base = makeFace ([&] (juce::Graphics& g) { g.drawImageTransformed (cleanPanel, juce::AffineTransform::translation (-viewX, -viewY).scaled (d)); }, false);
    s.logo = makeFace ([&] (juce::Graphics& g) { g.drawImageTransformed (artwork, juce::AffineTransform::translation (-viewX, -viewY).scaled (d)); }, false);
    s.knobs = makeFace ([&] (juce::Graphics& g) { drawKnobs (g, d); }, true);
    // Only the band with the knobs and their names is kept, so fading it is cheap.
    s.knobsTop = juce::jmax (0, (int) std::floor (588.0f * d));
    s.knobs = s.knobs.getClippedImage ({ 0, s.knobsTop, W, juce::jmin (H, (int) std::ceil (905.0f * d)) - s.knobsTop }).createCopy();

    // Only the logo rows of the logo picture are needed.
    s.logoH = juce::jmin (H, (int) std::ceil ((float) SceneData::logoRows * d) + 1);
    s.logo = s.logo.getClippedImage ({ 0, 0, W, s.logoH }).createCopy();
    s.logoNow = s.logo.createCopy();
    s.wiped.assign ((size_t) (W * s.logoH), 0.0f);

    // Wipe events: each panel pixel gives up its share to the face pixel it falls in.
    const int mw = cleanArt.getWidth(), mh = juce::jmin (cleanArt.getHeight(), SceneData::logoRows);
    std::vector<int> count ((size_t) (W * s.logoH), 0);
    auto faceIndex = [&] (int x, int y)
    {
        const int fx = juce::jlimit (0, W - 1, (int) (((float) x + 0.5f) * d));
        const int fy = juce::jlimit (0, s.logoH - 1, (int) (((float) y + 0.5f) * d));
        return fy * W + fx;
    };
    for (int y = 0; y < mh; ++y)
        for (int x = 0; x < mw; ++x)
            ++count[(size_t) faceIndex (x, y)];

    const int maxMs = (int) (SceneData::wipeEnd * 1000.0f) + 2;
    s.bucketStart.assign ((size_t) maxMs + 2, 0);
    auto msOf = [maxMs] (int v) { return juce::jlimit (0, maxMs, v); };
    for (int y = 0; y < mh; ++y)
        for (int x = 0; x < mw; ++x)
        {
            const auto i = (size_t) (y * mw + x);
            ++s.bucketStart[(size_t) msOf (wipeFirst[i]) + 1];
            if (wipeShare[i] < 255)
                ++s.bucketStart[(size_t) msOf (wipeSecond[i]) + 1];
        }
    for (size_t k = 1; k < s.bucketStart.size(); ++k)
        s.bucketStart[k] += s.bucketStart[k - 1];
    s.events.resize ((size_t) s.bucketStart.back());
    auto fill = s.bucketStart;
    for (int y = 0; y < mh; ++y)
        for (int x = 0; x < mw; ++x)
        {
            const auto i = (size_t) (y * mw + x);
            const int f = faceIndex (x, y);
            const float each = 1.0f / (float) count[(size_t) f];
            const float share = (float) wipeShare[i] / 255.0f;
            s.events[(size_t) fill[(size_t) msOf (wipeFirst[i])]++] = { f, each * share };
            if (wipeShare[i] < 255)
                s.events[(size_t) fill[(size_t) msOf (wipeSecond[i])]++] = { f, each * (1.0f - share) };
        }
    s.doneMs = -1;
    stepScene (0.0f);
}

void FkrUprEditor::stepScene (float seconds)
{
    auto& s = *scene;
    if (getWidth() != s.width || std::abs (juce::jmin (1.0f, (float) getWidth() / viewW * screenScale) - s.detail) > 0.001f)
        prepareScene();

    s.t += seconds;
    if (s.t >= sceneEnd)
    {
        finishScene();
        return;
    }

    // Wipe: apply the events up to now and recolour the face pixels they touch.
    const int nowMs = juce::jmin ((int) s.bucketStart.size() - 2, (int) (s.t * 1000.0f));
    if (nowMs > s.doneMs)
    {
        const int from = s.bucketStart[(size_t) (s.doneMs + 1)], to = s.bucketStart[(size_t) nowMs + 1];
        if (to > from)
        {
            const int W = s.logo.getWidth();
            const juce::Image::BitmapData logo (s.logo, juce::Image::BitmapData::readOnly);
            const juce::Image::BitmapData base (s.base, juce::Image::BitmapData::readOnly);
            juce::Image::BitmapData now (s.logoNow, juce::Image::BitmapData::readWrite);
            for (int e = from; e < to; ++e)
            {
                const auto [f, amount] = s.events[(size_t) e];
                auto& w = s.wiped[(size_t) f];
                w = juce::jmin (1.0f, w + amount);
                const int x = f % W, y = f / W;
                const auto* l = reinterpret_cast<const juce::PixelARGB*> (logo.getPixelPointer (x, y));
                const auto* b = reinterpret_cast<const juce::PixelARGB*> (base.getPixelPointer (x, y));
                auto* o = reinterpret_cast<juce::PixelARGB*> (now.getPixelPointer (x, y));
                o->setARGB (255,
                            clampByte ((float) l->getRed()   + w * (float) (b->getRed()   - l->getRed())),
                            clampByte ((float) l->getGreen() + w * (float) (b->getGreen() - l->getGreen())),
                            clampByte ((float) l->getBlue()  + w * (float) (b->getBlue()  - l->getBlue())));
            }
        }
        s.doneMs = nowMs;
    }
    repaint();
}

void FkrUprEditor::showSceneAt (float seconds)
{
    if (scene == nullptr)
        startScene();
    if (scene == nullptr)
        return;
    stepScene (juce::jmax (0.0f, seconds - scene->t));
}

void FkrUprEditor::finishScene()
{
    scene.reset();
    cover.setVisible (false);
    watcher.reset();
    formantFader.setVisible (processor.formantIsFound());
    shownFormant = 99.0f;
    repaint();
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

    g.setColour (juce::Colour (0xffd8d8d8));
    g.setFont (juce::FontOptions (h * 0.42f, juce::Font::bold));
    g.drawFittedText (shownText, r.toNearestInt(), juce::Justification::centred, 1);
}

void FkrUprEditor::PresetBar::mouseDown (const juce::MouseEvent& e)
{
    const float h = (float) getHeight();
    if ((float) e.x < h)                           step (-1);
    else if ((float) e.x > (float) getWidth() - h) step (+1);
    else                                           showMenu();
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
