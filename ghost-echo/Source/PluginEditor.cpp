#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Layout;

namespace
{
    const juce::Colour cyan (0, 230, 243);

    // Same order as Layout::KnobIndex.
    const char* const knobIds[numKnobs]    = { ParamIDs::color, ParamIDs::reverb, ParamIDs::widener, ParamIDs::feedback, ParamIDs::presence };
    const char* const knobWords[numKnobs]  = { "COLOR", "REVERB", "WIDEN", "FEEDBACK", "PRESENCE" };
    const char* const faderIds[numFaders]   = { ParamIDs::dry, ParamIDs::wet, ParamIDs::sidechain };
    const char* const faderWords[numFaders] = { "DRY", "WET", "SIDECHAIN" };

    // Paint in design pixels inside a component that covers `area` of the design.
    void useDesignPixels (juce::Graphics& g, const juce::Component& c, juce::Rectangle<float> area)
    {
        g.addTransform (juce::AffineTransform::translation (-area.getX(), -area.getY())
                            .scaled ((float) c.getWidth() / area.getWidth(), (float) c.getHeight() / area.getHeight()));
    }

    juce::Rectangle<float> rect (Area a) { return { a.x, a.y, a.w, a.h }; }

    // A smaller copy in which every source pixel counts, so fine lines stay clean.
    juce::Image shrink (const juce::Image& source, int w, int h)
    {
        const int sw = source.getWidth(), sh = source.getHeight();
        if (w >= sw || h >= sh)
            return source;

        struct Span { int first, last; float head, tail; };
        auto spans = [] (int from, int to)
        {
            std::vector<Span> s;
            for (int i = 0; i < to; ++i)
            {
                const double a = (double) i * from / to, b = (double) (i + 1) * from / to;
                const int first = (int) a, last = juce::jmin (from - 1, (int) std::ceil (b) - 1);
                s.push_back ({ first, last, (float) (first + 1 - a), (float) (b - last) });
            }
            return s;
        };
        const auto across = spans (sw, w), down = spans (sh, h);

        const auto in = juce::SoftwareImageType().convert (source).convertedToFormat (juce::Image::ARGB);
        juce::Image result (juce::Image::ARGB, w, h, false, juce::SoftwareImageType());
        const juce::Image::BitmapData src (in, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dst (result, juce::Image::BitmapData::writeOnly);

        std::vector<float> row ((size_t) w * 4);
        for (int y = 0; y < h; ++y)
        {
            std::fill (row.begin(), row.end(), 0.0f);
            const auto& v = down[(size_t) y];
            for (int sy = v.first; sy <= v.last; ++sy)
            {
                const float wy = sy == v.first ? v.head : sy == v.last ? v.tail : 1.0f;
                const auto* p = src.getLinePointer (sy);
                for (int x = 0; x < w; ++x)
                {
                    const auto& u = across[(size_t) x];
                    for (int sx = u.first; sx <= u.last; ++sx)
                    {
                        const float weight = wy * (sx == u.first ? u.head : sx == u.last ? u.tail : 1.0f);
                        for (int c = 0; c < 4; ++c)
                            row[(size_t) (x * 4 + c)] += weight * (float) p[sx * 4 + c];
                    }
                }
            }
            const float norm = (float) w * (float) h / ((float) sw * (float) sh);
            auto* out = dst.getLinePointer (y);
            for (size_t i = 0; i < row.size(); ++i)
                out[i] = (juce::uint8) juce::jlimit (0, 255, (int) (row[i] * norm + 0.5f));
        }
        return result;
    }

    juce::Point<float> onCircle (float degrees, float radius)      // clockwise from the top
    {
        const float a = juce::degreesToRadians (degrees);
        return { radius * std::sin (a), -radius * std::cos (a) };
    }

    juce::PathStrokeType roundStroke (float width)
    {
        return { width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded };
    }

    // Brushed silver, lighter at the top, like the design's lettering.
    juce::ColourGradient silver (float top, float bottom)
    {
        return { juce::Colour (0xfffbfbfb), 0.0f, top, juce::Colour (0xffb8b6b6), 0.0f, bottom, false };
    }

    // A word of exactly this cap height and width, centred on (x, y).
    void drawWord (juce::Graphics& g, const GhostLook& look, const juce::String& word, float x, float y, float capHeight, float wantedWidth)
    {
        const auto font = look.fontWithCapHeight (capHeight);
        juce::Path shape;
        float pen = 0.0f;
        std::vector<juce::Path> letters;
        float inkWidth = 0.0f;
        for (auto c : word)
        {
            juce::GlyphArrangement one;
            one.addLineOfText (font, juce::String::charToString (c), 0.0f, 0.0f);
            juce::Path p;
            one.createPath (p);
            p.applyTransform (juce::AffineTransform::translation (-p.getBounds().getX(), 0.0f));
            inkWidth += p.getBounds().getWidth();
            letters.push_back (p);
        }
        const float gap = (wantedWidth - inkWidth) / (float) juce::jmax (1, (int) letters.size() - 1);
        for (auto& p : letters)
        {
            const float w = p.getBounds().getWidth();
            p.applyTransform (juce::AffineTransform::translation (pen, 0.0f));
            shape.addPath (p);
            pen += w + gap;
        }
        shape.applyTransform (juce::AffineTransform::translation (x - wantedWidth * 0.5f, y + capHeight * 0.5f));
        g.setGradientFill (silver (y - capHeight * 0.4f, y + capHeight * 0.5f));
        g.fillPath (shape);
    }

    // The design's button: black, with light catching its rounded edge.
    void drawBox (juce::Graphics& g, juce::Rectangle<float> r, float corner)
    {
        g.setGradientFill ({ juce::Colour (0xff8f8d8d), 0.0f, r.getY(), juce::Colour (0xff767474), 0.0f, r.getBottom(), false });
        g.fillRoundedRectangle (r, corner);
        juce::ColourGradient lip (juce::Colour (0xffffffff), 0.0f, r.getY(), juce::Colour (0xffe8e8e8), 0.0f, r.getBottom(), false);
        lip.addColour (0.18, juce::Colour (0xff6c6a6a));
        lip.addColour (0.85, juce::Colour (0xff555353));
        g.setGradientFill (lip);
        g.fillRoundedRectangle (r.reduced (1.2f), corner - 1.2f);
        g.setGradientFill ({ juce::Colour (0xff131112), 0.0f, r.getY(), juce::Colour (0xff050304), 0.0f, r.getBottom(), false });
        g.fillRoundedRectangle (r.reduced (3.0f), corner - 3.0f);
    }

    // From 0 to 1 between two moments, starting and landing gently.
    float glide (double now, double from, double to)
    {
        const double t = juce::jlimit (0.0, 1.0, (now - from) / (to - from));
        return (float) (t * t * t * (t * (t * 6.0 - 15.0) + 10.0));
    }

    // The scene, in seconds: the smoke at the beanie goes, then the lights, then the film
    // runs, then everything comes back and Formant wakes up.
    constexpr float logoScale = 17.0f / 242.0f;
    constexpr double filmStart = 277.0 / 60.0 - 3.25, lightsOut = 1.35, allBlack = 2.4, lightsOn = 13.6, allBack = 14.6;

    void prepareSlider (juce::Slider& s)
    {
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        s.setPaintingIsUnclipped (true);
    }
}

// ---- Look -------------------------------------------------------------------

GhostLook::GhostLook()
    : typeface (juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratSemiBold_ttf, (size_t) BinaryData::MontserratSemiBold_ttfSize))
{
    setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xff101012));
    setColour (juce::BubbleComponent::outlineColourId, juce::Colour (0xff4a4a50));
    setColour (juce::TooltipWindow::textColourId, juce::Colour (0xfff0f0f2));
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff0b0b0d));
    setColour (juce::PopupMenu::textColourId, juce::Colour (0xffe4e4e8));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, cyan.withAlpha (0.22f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
}

void GhostLook::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (juce::Colour (0xff5a5a60));
    g.drawRect (0, 0, w, h);
}

juce::Slider::SliderLayout GhostLook::getSliderLayout (juce::Slider& s)
{
    auto layout = juce::LookAndFeel_V4::getSliderLayout (s);
    if (auto* f = dynamic_cast<GhostFader*> (&s))      // the handle follows the mouse exactly
    {
        const int travel = juce::roundToInt (faderTravel * f->place.length * (float) s.getHeight() / f->getArea().getHeight());
        layout.sliderBounds = f->place.horizontal ? s.getLocalBounds().withSizeKeepingCentre (travel, s.getHeight())
                                                  : s.getLocalBounds().withSizeKeepingCentre (s.getWidth(), travel);
    }
    return layout;
}

juce::Font GhostLook::fontWithCapHeight (float capHeight) const
{
    // Montserrat's capitals are 0.7 em tall.
    return juce::Font (juce::FontOptions (typeface).withPointHeight (capHeight / 0.7f));
}

// ---- Knob -------------------------------------------------------------------

GhostKnob::GhostKnob (const Layout::Knob& k, bool bothWays) : place (k), twoWay (bothWays)
{
    prepareSlider (*this);
    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    setRotaryParameters (juce::degreesToRadians (360.0f - sweep), juce::degreesToRadians (360.0f + sweep), true);
    setMouseDragSensitivity (220);
    art = juce::ImageCache::getFromMemory (BinaryData::knob_png, BinaryData::knob_pngSize);
}

juce::Rectangle<float> GhostKnob::getArea() const
{
    return juce::Rectangle<float> (256.0f * place.size, 256.0f * place.size).withCentre ({ place.x, place.y });
}

void GhostKnob::setDimmed (bool shouldDim)
{
    if (std::exchange (dimmed, shouldDim) != shouldDim)
        repaint();
}

void GhostKnob::resized()
{
    juce::Slider::resized();
    bodyScale = 0.0f;
}

void GhostKnob::paint (juce::Graphics& g)
{
    // A copy of the metal knob at exactly this screen's resolution.
    const float pixels = knobPicture / 256.0f * (float) getWidth() * g.getInternalContext().getPhysicalPixelScaleFactor();
    if (std::abs (pixels - bodyScale) > 0.01f)
    {
        bodyScale = pixels;
        body = shrink (art, juce::roundToInt (pixels), juce::roundToInt (pixels));
    }

    useDesignPixels (g, *this, getArea());
    g.addTransform (juce::AffineTransform::scale (place.size).translated (place.x, place.y));
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (body, juce::Rectangle<float> (knobPicture, knobPicture).withCentre ({}));

    // Ticks
    g.setColour (juce::Colour (0xfff4f4f6));
    for (int i = -ticksEachSide; i <= ticksEachSide; ++i)
    {
        const float a = sweep * (float) i / (float) ticksEachSide;
        g.drawLine ({ onCircle (a, tickInner), onCircle (a, tickOuter) }, tickWidth);
    }

    const auto light = dimmed ? juce::Colour (0xff4b5356) : cyan;

    // The light always reaches exactly as far as the pointer.
    const float turned = (float) valueToProportionOfLength (getValue());
    const float pointer = sweep * (2.0f * turned - 1.0f);
    const float from = twoWay ? juce::jmin (0.0f, pointer) : -sweep, to = twoWay ? juce::jmax (0.0f, pointer) : pointer;
    if (to - from > 0.7f)
    {
        juce::Path arc;
        arc.addCentredArc (0.0f, 0.0f, ringRadius, ringRadius, 0.0f, juce::degreesToRadians (from), juce::degreesToRadians (to), true);

        // Glow: many faint wide strokes under the bright one.
        const float fadeIn = juce::jmin (1.0f, (to - from) / 12.0f);
        for (int i = 0; i < 9 && ! dimmed; ++i)
        {
            g.setColour (light.withAlpha (fadeIn * (0.020f + 0.011f * (float) i)));
            g.strokePath (arc, roundStroke (30.0f - 2.8f * (float) i));
        }
        g.setColour (light);
        g.strokePath (arc, roundStroke (ringWidth));
        juce::Path shine;
        shine.addCentredArc (0.0f, 0.0f, ringRadius + 1.7f, ringRadius + 1.7f, 0.0f, juce::degreesToRadians (from), juce::degreesToRadians (to), true);
        juce::ColourGradient top (juce::Colours::white.withAlpha (dimmed ? 0.3f : 0.85f), 0.0f, -ringRadius, juce::Colours::white.withAlpha (0.0f), 0.0f, 0.0f, false);
        g.setGradientFill (top);
        g.strokePath (shine, roundStroke (1.3f));
    }

    // Pointer
    const juce::Line<float> mark (onCircle (pointer, pointerInner), onCircle (pointer, pointerOuter));
    juce::Path p;
    p.startNewSubPath (mark.getStart());
    p.lineTo (mark.getEnd());
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.strokePath (p, roundStroke (pointerWidth + 1.6f), juce::AffineTransform::translation (0.0f, 0.9f));
    g.setColour (juce::Colour (dimmed ? 0xff8a8a8c : 0xfff3f3f3));
    g.strokePath (p, roundStroke (pointerWidth));
}

// ---- Fader ------------------------------------------------------------------

GhostFader::GhostFader (const Layout::Fader& f, bool bothWays) : place (f), twoWay (bothWays)
{
    prepareSlider (*this);
    setSliderStyle (f.horizontal ? juce::Slider::LinearHorizontal : juce::Slider::LinearVertical);
    setSliderSnapsToMousePosition (false);
}

juce::Rectangle<float> GhostFader::getArea() const
{
    const float along = faderTravel * place.length + 66.4f;
    const juce::Rectangle<float> r (place.horizontal ? along : 90.0f, place.horizontal ? 90.0f : along);
    return r.withCentre ({ place.x, place.y });
}

void GhostFader::paint (juce::Graphics& g)
{
    useDesignPixels (g, *this, getArea());
    paintAt (g, (float) valueToProportionOfLength (getValue()));
}

void GhostFader::paintAt (juce::Graphics& g, float v)
{
    juce::Graphics::ScopedSaveState whole (g);
    g.addTransform (juce::AffineTransform::translation (place.x, place.y));
    const float travel = faderTravel * place.length;
    const float y = travel * (0.5f - v);

    // Drawn upright around (0, 0); a sideways slider is the same drawing on its side.
    g.saveState();
    if (place.horizontal)
        g.addTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi));

    // Ticks
    g.setColour (juce::Colour (0xfff4f4f6));
    const int marks = juce::roundToInt (6.0f * place.length);
    for (int i = 0; i <= marks; ++i)
    {
        const float ty = travel * ((float) i / (float) marks - 0.5f);
        g.drawLine (-35.2f, ty, -24.8f, ty, 2.6f);
        g.drawLine (25.0f, ty, 35.4f, ty, 2.6f);
    }

    // Slot
    const juce::Rectangle<float> slot (-11.8f, -travel * 0.5f - 16.6f, 23.6f, travel + 40.8f);
    g.setGradientFill ({ juce::Colour (0xff0c0b0b), 0.0f, slot.getY(), juce::Colour (0xff2b2a2a), 0.0f, slot.getY() + 50.0f, false });
    g.fillRoundedRectangle (slot, 11.8f);
    g.setGradientFill ({ juce::Colour (0x00ffffff), 0.0f, slot.getBottom() - 9.0f, juce::Colour (0x88cfe8ec), 0.0f, slot.getBottom(), false });
    g.drawRoundedRectangle (slot.reduced (0.8f), 11.0f, 1.2f);
    g.setColour (juce::Colour (0xff020102));
    g.fillRoundedRectangle (slot.reduced (6.6f, 7.0f), 5.2f);

    // Light, from the bottom (or the middle) to the handle
    const float bottom = travel * 0.5f + 16.0f;
    {
        const auto light = twoWay ? juce::Rectangle<float>::leftTopRightBottom (-3.7f, juce::jmin (0.0f, y), 3.7f, juce::jmax (0.0f, y))
                                  : juce::Rectangle<float> (-3.7f, y, 7.4f, bottom - y);
        for (int i = 0; i < 8; ++i)
        {
            const float grow = 15.0f - 1.9f * (float) i;
            g.setColour (cyan.withAlpha (0.010f + 0.005f * (float) i));
            g.fillRoundedRectangle (light.expanded (grow, grow * 0.6f), 3.7f + grow);
        }
        g.setColour (cyan);
        g.fillRoundedRectangle (light, 3.7f);
    }

    g.restoreState();

    // Handle, always lit from above
    const juce::Point<float> middle (place.horizontal ? -y : 0.0f, place.horizontal ? 0.0f : y);
    const auto handle = (place.horizontal ? juce::Rectangle<float> (35.4f, 68.4f) : juce::Rectangle<float> (68.4f, 35.4f)).withCentre (middle);
    g.setGradientFill ({ juce::Colours::black.withAlpha (0.55f), 0.0f, handle.getBottom() - 3.0f, juce::Colours::transparentBlack, 0.0f, handle.getBottom() + 7.0f, false });
    g.fillRoundedRectangle (handle.translated (0.0f, 6.0f), 6.0f);
    g.setColour (juce::Colour (0xff171616));
    g.fillRoundedRectangle (handle, 6.4f);
    juce::ColourGradient rim (juce::Colour (0xfff6f6f6), 0.0f, handle.getY() + 1.0f, juce::Colour (0xff4a4848), 0.0f, handle.getBottom(), false);
    const double lip = 3.5 / handle.getHeight();
    rim.addColour (lip, juce::Colour (0xffb0aeae));
    rim.addColour (2.4 * lip, juce::Colour (0xff454343));
    rim.addColour (0.80, juce::Colour (0xff2a2828));
    g.setGradientFill (rim);
    g.fillRoundedRectangle (handle.reduced (1.0f), 5.6f);
    juce::ColourGradient body (juce::Colour (0xff3c3a3a), 0.0f, handle.getY() + 3.0f, juce::Colour (0xff232121), 0.0f, handle.getBottom() - 2.0f, false);
    g.setGradientFill (body);
    g.fillRoundedRectangle (handle.reduced (2.4f, 2.9f).translated (0.0f, 0.5f), 4.4f);
    const auto mark = (place.horizontal ? juce::Rectangle<float> (23.8f, 5.8f) : juce::Rectangle<float> (5.8f, 23.8f)).withCentre (middle);
    g.setColour (juce::Colour (0xff100f0f));
    g.fillRoundedRectangle (mark.expanded (1.0f), 3.9f);
    g.setGradientFill (silver (mark.getY(), mark.getBottom() + 10.0f));
    g.fillRoundedRectangle (mark, 2.9f);
}

// ---- Formant ------------------------------------------------------------------

FormantFader::FormantFader() : GhostFader (Layout::formant, true) {}

juce::Rectangle<float> FormantFader::getArea() const
{
    auto r = GhostFader::getArea().expanded (0.0f, 6.0f);
    return r.withLeft (formantWordX - 28.0f);
}

bool FormantFader::hitTest (int x, int)
{
    return (float) x > ((place.x - 40.0f) - getArea().getX()) * (float) getWidth() / getArea().getWidth();
}

void FormantFader::mouseDown (const juce::MouseEvent& e)
{
    setWake (wakeLength);
    GhostFader::mouseDown (e);
}

void FormantFader::setWake (double seconds)
{
    seconds = juce::jlimit (0.0, wakeLength, seconds);
    if (seconds != std::exchange (wake, seconds))
        repaint();
    if (wake >= wakeLength)
        glow = {};
}

void FormantFader::paintWord (juce::Graphics& g)
{
    const juce::String word ("FORMANT");
    const auto font = static_cast<GhostLook&> (getLookAndFeel()).fontWithCapHeight (place.labelHeight);
    for (int i = 0; i < word.length(); ++i)
    {
        juce::GlyphArrangement one;
        one.addLineOfText (font, word.substring (i, i + 1), 0.0f, 0.0f);
        juce::Path p;
        one.createPath (p);
        const float y = place.y + ((float) i - 3.0f) * formantWordPitch;
        g.setGradientFill (silver (y - place.labelHeight * 0.4f, y + place.labelHeight * 0.5f));
        g.fillPath (p, juce::AffineTransform::translation (formantWordX - p.getBounds().getCentreX(), y + place.labelHeight * 0.5f));
    }
}

void FormantFader::paint (juce::Graphics& g)
{
    const auto area = getArea();
    useDesignPixels (g, *this, area);
    const float value = (float) valueToProportionOfLength (getValue());
    if (wake >= wakeLength)
    {
        paintWord (g);
        paintAt (g, value);
        return;
    }

    // Up to the top, down to the bottom, and home.
    const auto u = wake;
    const float at = 0.5f + 0.5f * glide (u, 1.25, 1.95) - glide (u, 2.0, 2.95) + value * glide (u, 3.0, 3.7);

    // A soft light that everything gives off as it comes on: made once, small, and stretched.
    if (glow.isNull())
    {
        const int w = juce::roundToInt (area.getWidth() * 0.5f), h = juce::roundToInt (area.getHeight() * 0.5f);
        juce::Image shape (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        {
            juce::Graphics s (shape);
            s.addTransform (juce::AffineTransform::translation (-area.getX(), -area.getY()).scaled (0.5f));
            paintWord (s);
            paintAt (s, 0.5f);
        }
        juce::ImageConvolutionKernel blur (13);
        blur.createGaussianBlur (4.5f);
        blur.setOverallSum (1.0f);
        glow = shape.createCopy();
        blur.applyToImage (glow, shape, shape.getBounds());
    }

    const float front = area.getBottom() - (area.getHeight() + 14.0f) * glide (u, 0.05, 1.0);
    {
        juce::Graphics::ScopedSaveState save (g);
        if (front > area.getY() - 14.0f)
        {
            // Below the climbing light everything shows, with a soft edge.
            const float below = juce::jmax (1.0f, area.getBottom() - front);
            juce::Image mask (juce::Image::ARGB, 1, juce::jmax (1, juce::roundToInt (below)), true, juce::SoftwareImageType());
            for (int y = 0; y < mask.getHeight(); ++y)
                mask.setPixelAt (0, y, juce::Colours::white.withAlpha (juce::jmin (1.0f, (float) y / 14.0f)));
            g.reduceClipRegion (mask, juce::AffineTransform::scale (area.getWidth(), below / (float) mask.getHeight()).translated (area.getX(), front));
        }
        paintWord (g);
        paintAt (g, at);
        const auto pulse = (float) (0.63 * std::exp (-juce::square ((u - 1.1) / 0.32)));
        if (pulse > 0.01f)
        {
            g.setColour (cyan.withAlpha (pulse));
            g.drawImage (glow, area, juce::RectanglePlacement::stretchToFit, true);
        }
    }

    const float beam = 0.75f * (float) juce::jmin (1.0, u / 0.2) * (1.0f - glide (u, 0.9, 1.35));
    if (beam > 0.01f)
    {
        g.addTransform (juce::AffineTransform::scale (1.7f, 1.0f, place.x, front));
        juce::ColourGradient light (cyan.withAlpha (beam), place.x, front, cyan.withAlpha (0.0f), place.x, front + 44.0f, true);
        for (double t : { 0.2, 0.4, 0.6, 0.8 })
            light.addColour (t, cyan.withAlpha (beam * (float) std::exp (-juce::square (t * 2.2))));
        g.setGradientFill (light);
        g.fillEllipse (juce::Rectangle<float> (88.0f, 88.0f).withCentre ({ place.x, front }));
    }
}

// ---- Rhythm box -------------------------------------------------------------

void GhostEchoEditor::RhythmBox::paint (juce::Graphics& g)
{
    const auto area = rect (Layout::rhythmBox);
    useDesignPixels (g, *this, area);
    drawBox (g, area.reduced (0.5f), 13.0f);

    const auto& look = static_cast<GhostLook&> (getLookAndFeel());
    const juce::String text (rhythms[shown].shortName);
    const bool isLong = text.length() > 4;
    g.setGradientFill (silver (462.0f, 488.0f));
    g.setFont (look.fontWithCapHeight (isLong ? 21.0f : 24.0f));
    juce::GlyphArrangement line;
    line.addLineOfText (g.getCurrentFont(), text, 0.0f, 0.0f);
    juce::Path shape;
    line.createPath (shape);
    const auto ink = shape.getBounds();
    const float middle = text.length() > 3 ? 180.0f : 195.6f;
    g.fillPath (shape, juce::AffineTransform::translation (middle - ink.getCentreX(), isLong ? 485.6f : 487.2f));

    juce::Path chevron;
    chevron.startNewSubPath (246.6f, 470.4f);
    chevron.lineTo (256.4f, 480.0f);
    chevron.lineTo (266.2f, 470.4f);
    g.strokePath (chevron, juce::PathStrokeType (4.4f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
}

void GhostEchoEditor::RhythmBox::choose (int index)
{
    auto* param = proc.apvts.getParameter (ParamIDs::rhythm);
    param->beginChangeGesture();
    param->setValueNotifyingHost (param->convertTo0to1 ((float) juce::jlimit (0, numRhythms - 1, index)));
    param->endChangeGesture();
    refresh();
}

void GhostEchoEditor::RhythmBox::step (int delta)
{
    const auto* here = std::find (std::begin (rhythmOrder), std::end (rhythmOrder), shown);
    choose (rhythmOrder[juce::jlimit (0, numRhythms - 1, (int) (here - rhythmOrder) + delta)]);
}

void GhostEchoEditor::RhythmBox::refresh()
{
    const int now = juce::jlimit (0, numRhythms - 1, juce::roundToInt (proc.apvts.getRawParameterValue (ParamIDs::rhythm)->load()));
    if (now != shown)
    {
        shown = now;
        repaint();
    }
}

void GhostEchoEditor::RhythmBox::mouseDown (const juce::MouseEvent&)
{
    juce::PopupMenu menu;
    juce::String group;
    for (int i : rhythmOrder)
    {
        const auto note = juce::String (rhythms[i].name).upToFirstOccurrenceOf (" ", false, false);
        if (group.isNotEmpty() && note != group)
            menu.addSeparator();
        group = note;
        menu.addItem (i + 1, rhythms[i].name, true, i == shown);
    }

    juce::Component::SafePointer<RhythmBox> safe (this);
    menu.setLookAndFeel (&getLookAndFeel());
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                        [safe] (int result) { if (safe != nullptr && result > 0) safe->choose (result - 1); });
}

void GhostEchoEditor::RhythmBox::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    wheel += w.isReversed ? -w.deltaY : w.deltaY;
    if (std::abs (wheel) >= 0.12f)
    {
        step (wheel > 0 ? 1 : -1);
        wheel = 0.0f;
    }
}

// ---- Color bypass -------------------------------------------------------------

void GhostEchoEditor::BypassButton::paintButton (juce::Graphics& g, bool isOver, bool isDown)
{
    const auto area = rect (bypassButton);
    useDesignPixels (g, *this, area);
    const bool lit = getToggleState();
    const auto r = area.reduced (2.0f);
    const float corner = 6.5f;

    g.setColour (lit ? cyan.withAlpha (0.16f) : juce::Colour (0xff0b0a0b));
    g.fillRoundedRectangle (r, corner);
    if (lit)
    {
        g.setColour (cyan.withAlpha (0.25f));
        g.drawRoundedRectangle (r, corner, 3.4f);
    }
    g.setColour (lit ? cyan : juce::Colour (isOver || isDown ? 0xffa8a6a6 : 0xff6e6c6c));
    g.drawRoundedRectangle (r, corner, 1.4f);

    g.setColour (lit ? juce::Colour (0xffd8fcff) : juce::Colour (isOver || isDown ? 0xffffffff : 0xffb4b2b2));
    g.setFont (static_cast<GhostLook&> (getLookAndFeel()).fontWithCapHeight (9.0f).withExtraKerningFactor (0.06f));
    g.drawText ("BYPASS", area, juce::Justification::centred, false);
}

// ---- Preset bar -------------------------------------------------------------

void GhostEchoEditor::PresetBar::paint (juce::Graphics& g)
{
    const auto area = rect (Layout::presetBar);
    useDesignPixels (g, *this, area);
    drawBox (g, area.reduced (0.5f), 10.0f);

    g.setColour (cyan);
    for (float side : { -1.0f, 1.0f })
    {
        const float x = area.getCentreX() + side * (area.getWidth() * 0.5f - 23.0f), y = area.getCentreY();
        juce::Path p;
        p.startNewSubPath (x - side * 3.6f, y - 7.2f);
        p.lineTo (x + side * 3.6f, y);
        p.lineTo (x - side * 3.6f, y + 7.2f);
        g.strokePath (p, juce::PathStrokeType (3.2f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }

    g.setGradientFill (silver (area.getCentreY() - 8.0f, area.getCentreY() + 10.0f));
    g.setFont (static_cast<GhostLook&> (getLookAndFeel()).fontWithCapHeight (13.0f));
    g.drawText (shownText, area.reduced (40.0f, 0.0f), juce::Justification::centred, true);
}

void GhostEchoEditor::PresetBar::mouseDown (const juce::MouseEvent& e)
{
    if (e.x < getHeight())                    step (-1);
    else if (e.x > getWidth() - getHeight())  step (+1);
    else                                      showMenu();
}

void GhostEchoEditor::PresetBar::step (int delta)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
    refresh();
}

void GhostEchoEditor::PresetBar::refresh()
{
    auto text = proc.getProgramName (proc.getCurrentProgram());
    if (proc.presetIsModified())
        text << " *";
    if (text != shownText)
    {
        shownText = text;
        repaint();
    }
}

void GhostEchoEditor::PresetBar::showMenu()
{
    juce::PopupMenu menu;
    for (int i = 0; i < numFactoryPresets; ++i)
    {
        juce::PopupMenu::Item item (factoryPresets[i].name);
        item.itemID = i + 1;
        item.isTicked = i == proc.getCurrentProgram();
        item.shortcutKeyDescription = factoryPresets[i].use;
        menu.addItem (item);
        if (i == 0)
            menu.addSeparator();
    }

    juce::Component::SafePointer<PresetBar> safe (this);
    menu.setLookAndFeel (&getLookAndFeel());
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

// ---- Editor -----------------------------------------------------------------

GhostEchoEditor::GhostEchoEditor (GhostEchoProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    setOpaque (true);
    setLookAndFeel (&look);
    panelArt = juce::ImageFileFormat::loadFrom (BinaryData::panel_jpg, (size_t) BinaryData::panel_jpgSize);

    auto setUp = [this] (juce::Slider& s, const char* id)
    {
        auto* param = processor.apvts.getParameter (id);
        s.setTitle (param->getName (64));
        s.setPopupDisplayEnabled (true, false, this);
        addAndMakeVisible (s);
        attachments.add (new juce::AudioProcessorValueTreeState::SliderAttachment (processor.apvts, id, s));
        s.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    };
    for (int i = 0; i < numFaders; ++i)
        setUp (*faders.add (new GhostFader (Layout::faders[i])), faderIds[i]);
    for (int i = 0; i < numKnobs; ++i)
        setUp (*knobs.add (new GhostKnob (Layout::knobs[i], i == color)), knobIds[i]);

    setUp (formant, ParamIDs::formant);
    formant.setTitle ("Formant");
    formant.setVisible (Secret::isFound());

    addAndMakeVisible (rhythmBox);
    addAndMakeVisible (bypass);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, ParamIDs::colorBypass, bypass);
    addAndMakeVisible (presetBar);
    refresh();

    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (width / height);
        c->setSizeLimits (600, 400, 1536, 1024);
    }
    setSize (900, 600);
    watcher.start (codeValues(), juce::Time::getMillisecondCounterHiRes() * 0.001);
    startTimerHz (30);
}

GhostEchoEditor::~GhostEchoEditor()
{
    stopTimer();
    sceneClock.reset();
    putCodeBack();
    setLookAndFeel (nullptr);
}

void GhostEchoEditor::refresh()
{
    refreshNames();
    showGhosts (wantedGhosts());
}

void GhostEchoEditor::timerCallback()
{
    refreshNames();
    showGhosts (ghosts.towards (wantedGhosts()));

    if (scene != nullptr)
        return;
    if (Secret::isFound() && ! formant.isVisible())     // found in another window
        formant.setVisible (true);
    if (watcher.update (codeValues(), juce::Time::getMillisecondCounterHiRes() * 0.001, isMouseButtonDownAnywhere()) && isShowing())
        startScene();
}

// ---- The hidden scene ---------------------------------------------------------

const double GhostEchoEditor::sceneLength = allBack + 0.05 + FormantFader::wakeLength;

CodeWatcher::Values GhostEchoEditor::codeValues() const
{
    auto get = [this] (const char* id) { return processor.apvts.getParameter (id)->getValue(); };
    return { get (ParamIDs::feedback), get (ParamIDs::dry), get (ParamIDs::reverb), get (ParamIDs::widener), get (ParamIDs::presence) };
}

void GhostEchoEditor::putCodeBack()
{
    if (! std::exchange (codeToPutBack, false))
        return;
    const char* const ids[] = { ParamIDs::feedback, ParamIDs::dry, ParamIDs::reverb, ParamIDs::widener, ParamIDs::presence };
    for (size_t i = 0; i < CodeWatcher::size; ++i)
    {
        auto* param = processor.apvts.getParameter (ids[i]);
        if (std::abs (param->getValue() - CodeWatcher::code[i]) > 0.005f)
            continue;                                       // moved since, so leave it
        param->beginChangeGesture();
        param->setValueNotifyingHost (watcher.whereTheyWere()[i]);
        param->endChangeGesture();
    }
}

void GhostEchoEditor::startScene()
{
    if (scene != nullptr)
        return;
    firstTime = ! formant.isVisible();
    codeToPutBack = true;
    Secret::setFound();
    processor.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withParameterInfoChanged (true));

    scene = std::make_unique<SceneView> (*this);
    addAndMakeVisible (*scene);
    scene->setBounds (getLocalBounds());
    sceneStart = juce::Time::getMillisecondCounterHiRes() * 0.001;
    showScene (0.0);
    sceneClock = std::make_unique<juce::VBlankAttachment> (this, [this] { tickScene(); });
}

void GhostEchoEditor::tickScene()
{
    const double t = juce::Time::getMillisecondCounterHiRes() * 0.001 - sceneStart;
    showScene (t);
    if (t >= sceneLength)
        endScene();
}

void GhostEchoEditor::endScene()
{
    juce::Component::SafePointer<GhostEchoEditor> safe (this);     // not from inside its own callback
    juce::MessageManager::callAsync ([safe] { if (safe != nullptr && safe->scene == nullptr) safe->sceneClock.reset(); });
    putCodeBack();
    scene.reset();
    formant.setVisible (true);
    formant.setWake (FormantFader::wakeLength);
    smokeGone = 0.0f;
    quietFace = {};
    watcher.start (codeValues(), juce::Time::getMillisecondCounterHiRes() * 0.001);
    repaint();
}

void GhostEchoEditor::showScene (double t)
{
    if (scene == nullptr)
        return;
    sceneTime = t;
    const float smoke = glide (t, 0.1, 1.35) * (1.0f - glide (t, allBack + 0.1, allBack + 1.7));
    const float dark = glide (t, lightsOut, allBlack) * (1.0f - glide (t, lightsOn, allBack));

    if (t >= allBlack + 0.1)
        putCodeBack();                                      // out of sight, and the song sounds right again soon
    if (firstTime && t >= allBack)
    {
        formant.setWake (t - allBack);
        formant.setVisible (true);
    }
    if (smoke != std::exchange (smokeGone, smoke) && dark < 1.0f)
        repaint (0, 0, getWidth(), getHeight());
    scene->show (dark, t - filmStart);
    scene->setInterceptsMouseClicks (dark > 0.0f, false);
}

GhostEchoEditor::SceneView::SceneView (GhostEchoEditor& e)
    : owner (e), player (BinaryData::scene_film, (size_t) BinaryData::scene_filmSize),
      picture (juce::Image::ARGB, (int) Layout::scene.w, (int) Layout::scene.h, true, juce::SoftwareImageType()),
      logo (juce::Drawable::parseSVGPath (juce::String::fromUTF8 (BinaryData::logo_txt, BinaryData::logo_txtSize)))
{
    logo.setUsingNonZeroWinding (false);
}

void GhostEchoEditor::SceneView::mouseDown (const juce::MouseEvent&)
{
    if (owner.sceneTime > allBlack && owner.sceneTime < lightsOn)
        owner.sceneStart -= lightsOn - owner.sceneTime;
}

void GhostEchoEditor::SceneView::show (float newDarkness, double seconds)
{
    const bool changed = std::exchange (darkness, newDarkness) != newDarkness;
    setOpaque (darkness >= 1.0f);
    bool moved = false;
    if (darkness > 0.0f)
        moved = player.show (juce::jlimit (0, player.frames - 1, (int) (seconds * player.rate + 0.01)));
    if (moved)
    {
        const auto& p = player.picture();
        juce::Image::BitmapData out (picture, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < picture.getHeight(); ++y)
        {
            const auto *l = p.plane[0].row (y), *b = p.plane[1].row (y / 2), *r = p.plane[2].row (y / 2);
            auto* to = reinterpret_cast<juce::PixelARGB*> (out.getLinePointer (y));
            for (int x = 0; x < picture.getWidth(); ++x)
            {
                const int c = (int) l[x] << 10, cb = (int) b[x / 2] - 128, cr = (int) r[x / 2] - 128;
                auto clip = [] (int v) { return (juce::uint8) juce::jlimit (0, 255, (v + 512) >> 10); };
                to[x].setARGB (255, clip (c + 1436 * cr), clip (c - 352 * cb - 731 * cr), clip (c + 1816 * cb));
            }
        }
    }
    if (changed)
        repaint();
    else if (moved)
        repaint ((rect (Layout::scene) * ((float) getWidth() / width)).getSmallestIntegerContainer());
}

void GhostEchoEditor::SceneView::paint (juce::Graphics& g)
{
    if (darkness <= 0.0f)
        return;
    const auto film = rect (Layout::scene) * ((float) getWidth() / width);
    {
        juce::Graphics::ScopedSaveState save (g);
        g.excludeClipRegion (film.getSmallestIntegerContainer());
        g.fillAll (juce::Colours::black.withAlpha (darkness));
    }
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (film.getSmallestIntegerContainer());
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setOpacity (darkness);
        g.drawImage (picture, film.getSmallestIntegerContainer().toFloat());
    }
    const float scale = (float) getWidth() / width;
    g.setColour (juce::Colour (0xffacacb0).withAlpha (darkness));
    g.fillPath (logo, juce::AffineTransform::scale (logoScale).translated (1484.0f - 2150.0f * logoScale, 962.0f).scaled (scale));
}

GhostTrail::Look GhostEchoEditor::wantedGhosts() const
{
    auto get = [this] (const char* id) { return processor.apvts.getParameter (id)->getValue(); };
    return { get (ParamIDs::wet), get (ParamIDs::feedback), get (ParamIDs::reverb) };
}

void GhostEchoEditor::showGhosts (GhostTrail::Look look)
{
    if (look != ghosts)
    {
        ghosts = look;
        repaint ((rect (ghostTrail) * ((float) getWidth() / width)).getSmallestIntegerContainer());
    }
}

void GhostEchoEditor::refreshNames()
{
    rhythmBox.refresh();
    knobs[color]->setDimmed (processor.apvts.getRawParameterValue (ParamIDs::colorBypass)->load() > 0.5f);
    presetBar.refresh();
}

void GhostEchoEditor::drawLabels (juce::Graphics& g) const
{
    for (int i = 0; i < numKnobs; ++i)
    {
        const auto& k = Layout::knobs[i];
        drawWord (g, look, knobWords[i], k.x, k.labelY, k.labelHeight, k.labelWidth);
    }
    for (int i = 0; i < numFaders; ++i)
    {
        const auto& f = Layout::faders[i];
        drawWord (g, look, faderWords[i], f.x - (f.horizontal ? 0.0f : 1.0f), f.labelY, f.labelHeight, f.labelWidth);
    }
}

void GhostEchoEditor::makeFace (juce::Image& target, GhostTrail& behind, const juce::Image& panel, float scale) const
{
    const int w = juce::jmin (panel.getWidth(), juce::roundToInt (scale));
    const int h = juce::roundToInt ((float) w * height / width);
    target = shrink (panel, w, h).convertedToFormat (juce::Image::ARGB).createCopy();
    juce::Graphics f (target);
    f.addTransform (juce::AffineTransform::scale ((float) target.getWidth() / width, (float) target.getHeight() / height));
    drawLabels (f);
    behind.prepare (target, shrink);
}

void GhostEchoEditor::paint (juce::Graphics& g)
{
    // The panel and words are put together once, at this screen's own resolution.
    const float scale = (float) getWidth() * g.getInternalContext().getPhysicalPixelScaleFactor();
    if (std::abs (scale - faceScale) > 0.01f)
    {
        faceScale = scale;
        makeFace (face, trail, panelArt, scale);
        drawnGhosts.wet = -1.0f;
        quietFace = {};
    }
    if (ghosts != drawnGhosts)
    {
        drawnGhosts = ghosts;
        trail.draw (face, ghosts);
    }
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (face, getLocalBounds().toFloat());

    // During the hidden scene the smoke at the beanie fades away and back.
    if (smokeGone > 0.0f)
    {
        if (quietFace.isNull())
        {
            auto panel = panelArt.createCopy();
            {
                juce::Graphics p (panel);
                p.drawImage (juce::ImageFileFormat::loadFrom (BinaryData::quiet_png, (size_t) BinaryData::quiet_pngSize), panel.getBounds().toFloat());
            }
            makeFace (quietFace, quietTrail, panel, scale);
            drawnQuiet.wet = -1.0f;
        }
        if (ghosts != drawnQuiet)
        {
            drawnQuiet = ghosts;
            quietTrail.draw (quietFace, ghosts);
        }
        g.setOpacity (smokeGone);
        g.drawImage (quietFace, getLocalBounds().toFloat());
    }
}

void GhostEchoEditor::resized()
{
    const float s = (float) getWidth() / width;
    auto place = [s] (juce::Component& c, juce::Rectangle<float> area) { c.setBounds ((area * s).toNearestInt()); };
    for (auto* k : knobs)  place (*k, k->getArea());
    for (auto* f : faders) place (*f, f->getArea());
    place (formant, formant.getArea());
    if (scene != nullptr) scene->setBounds (getLocalBounds());
    place (rhythmBox, rect (Layout::rhythmBox));
    place (bypass, rect (bypassButton));
    place (presetBar, rect (Layout::presetBar));
}
