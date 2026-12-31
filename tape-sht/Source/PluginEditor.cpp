#include "PluginEditor.h"
#include "TapePath.h"
#include "BinaryData.h"

using namespace Layout;

namespace
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;

    const char* const knobIds[numKnobs] = { ParamIDs::warm, ParamIDs::color, ParamIDs::rust, ParamIDs::wobble };

    // Sampled from the lit rings in the design.
    const juce::Colour ringColours[numKnobs] = { juce::Colour (255, 62, 40), juce::Colour (0, 255, 225),
                                                 juce::Colour (255, 130, 20), juce::Colour (245, 225, 40) };

    // The tuning light of an old radio.
    const juce::Colour radioGreen (120, 255, 95);

    // Color is neon turquoise on the bright side and deep blue on the dark side.
    const juce::Colour darkSide (0, 26, 235);

    float smoothstep (float e0, float e1, float x)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (x - e0) / (e1 - e0));
        return t * t * (3.0f - 2.0f * t);
    }

    // How strongly each knob colours a given column of the title:
    // Warm T A, Color P E, Rust S H, Wobble T, each fading into the next.
    void titleWeights (float x, float w[numKnobs])
    {
        w[0] = 1.0f - smoothstep (640.0f, 740.0f, x);
        w[1] = smoothstep (625.0f, 725.0f, x) * (1.0f - smoothstep (815.0f, 905.0f, x));
        w[2] = smoothstep (825.0f, 905.0f, x) * (1.0f - smoothstep (975.0f, 1055.0f, x));
        w[3] = smoothstep (985.0f, 1055.0f, x);
    }

    // The square around a knob that its light can reach.
    Area ringBox (int knob)
    {
        return { std::floor (ringCentre[knob].x) - ringCrop / 2, std::floor (ringCentre[knob].y) - ringCrop / 2, (float) ringCrop, (float) ringCrop };
    }

    juce::uint8 toByte (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) (v + 0.5f)); }

    juce::PixelARGB blend (juce::PixelARGB from, juce::PixelARGB to, float amount)
    {
        auto mix = [amount] (int a, int b) { return toByte ((float) a + amount * (float) (b - a)); };
        return { 255, mix (from.getRed(), to.getRed()), mix (from.getGreen(), to.getGreen()), mix (from.getBlue(), to.getBlue()) };
    }

    juce::Image load (const char* data, int size, juce::Image::PixelFormat format = juce::Image::ARGB)
    {
        // Software images, so pixels can be changed directly on every system.
        return juce::SoftwareImageType().convert (juce::ImageFileFormat::loadFrom (data, (size_t) size)).convertedToFormat (format);
    }

    juce::PixelARGB* pixels (const juce::Image::BitmapData& d, int x, int y)
    {
        return reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y));
    }

    // From panel positions to face pixels. Whole numbers are the middle of a panel pixel.
    juce::AffineTransform toFace (float detail)
    {
        return juce::AffineTransform::translation (0.5f - viewX, 0.5f - viewY).scaled (detail);
    }
}

// Reads a picture anywhere between its pixels, for making smaller or turned copies.
// Large reductions go through half-size copies first, so fine detail doesn't shimmer.
struct Sampler
{
    Sampler (juce::Image source, float step)
    {
        while (step >= 1.9f)
        {
            juce::Image half (juce::Image::ARGB, source.getWidth() / 2, source.getHeight() / 2, false, juce::SoftwareImageType());
            {
                const juce::Image::BitmapData in (source, juce::Image::BitmapData::readOnly);
                juce::Image::BitmapData out (half, juce::Image::BitmapData::writeOnly);
                for (int y = 0; y < half.getHeight(); ++y)
                    for (int x = 0; x < half.getWidth(); ++x)
                    {
                        const auto *a = pixels (in, 2 * x, 2 * y), *b = pixels (in, 2 * x, 2 * y + 1);
                        auto mean = [] (int p, int q, int r, int s) { return (juce::uint8) ((p + q + r + s + 2) / 4); };
                        pixels (out, x, y)->setARGB (255, mean (a[0].getRed(),   a[1].getRed(),   b[0].getRed(),   b[1].getRed()),
                                                          mean (a[0].getGreen(), a[1].getGreen(), b[0].getGreen(), b[1].getGreen()),
                                                          mean (a[0].getBlue(),  a[1].getBlue(),  b[0].getBlue(),  b[1].getBlue()));
                    }
            }
            source = half;
            step *= 0.5f;
            shrink *= 0.5f;
        }
        image = source;
        data = std::make_unique<juce::Image::BitmapData> (image, juce::Image::BitmapData::readOnly);
    }

    // x and y are distances from the top-left corner of the full-size picture.
    juce::PixelARGB at (float x, float y) const
    {
        x = juce::jlimit (0.0f, (float) image.getWidth()  - 1.001f, x * shrink - 0.5f);
        y = juce::jlimit (0.0f, (float) image.getHeight() - 1.001f, y * shrink - 0.5f);
        const int x0 = (int) x, y0 = (int) y;
        const float fx = x - (float) x0, fy = y - (float) y0;
        const auto *a = pixels (*data, x0, y0), *b = pixels (*data, x0, y0 + 1);
        auto mix = [fx, fy] (float p, float q, float r, float s) { return toByte ((p + fx * (q - p)) * (1.0f - fy) + (r + fx * (s - r)) * fy); };
        return { 255, mix (a[0].getRed(),   a[1].getRed(),   b[0].getRed(),   b[1].getRed()),
                      mix (a[0].getGreen(), a[1].getGreen(), b[0].getGreen(), b[1].getGreen()),
                      mix (a[0].getBlue(),  a[1].getBlue(),  b[0].getBlue(),  b[1].getBlue()) };
    }

    juce::Image image;
    std::unique_ptr<juce::Image::BitmapData> data;
    float shrink = 1.0f;
};

// ---- Tape machine -----------------------------------------------------------

TapeMachine::TapeMachine()
{
    setOpaque (true);
    setInterceptsMouseClicks (false, false);
    windowArt = load (BinaryData::window_jpg, BinaryData::window_jpgSize);
    shineArt  = load (BinaryData::shine_jpg,  BinaryData::shine_jpgSize);
    reelArt   = load (BinaryData::reels_jpg,  BinaryData::reels_jpgSize);
    metalArt  = load (BinaryData::metal_png,  BinaryData::metal_pngSize);
    rollerArt = load (BinaryData::rollers_jpg, BinaryData::rollers_jpgSize);
}

TapeMachine::TapeMachine (const TapeMachine& withTape, juce::Image bareWindow)
    : windowArt (bareWindow), shineArt (withTape.shineArt), reelArt (withTape.reelArt),
      metalArt (withTape.metalArt), rollerArt (withTape.rollerArt), threaded (false)
{
}

void TapeMachine::setView (float newScale, juce::Point<float> panelPositionOfCorner)
{
    scale = newScale;
    corner = panelPositionOfCorner;
    detail = 0.0f;       // remake the picture
}

juce::Rectangle<int> TapeMachine::getMovingArea() const
{
    return juce::Rectangle<float> ((moving.x - corner.x) * scale, (moving.y - corner.y) * scale, moving.w * scale, moving.h * scale)
               .getSmallestIntegerContainer();
}

bool TapeMachine::matchScreen()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return false;

    // Past this the artwork has no more to give, so very large windows are stretched.
    const float wanted = juce::jmin (windowDetail, scale * screenScale);
    if (std::abs (wanted - detail) < 0.002f)
        return false;

    build (wanted);
    render();
    return true;
}

void TapeMachine::build (float pixelsPerPanelPixel)
{
    detail = pixelsPerPanelPixel;
    const float step = 1.0f / detail;
    const int w = juce::roundToInt ((float) getWidth()  / scale * detail);
    const int h = juce::roundToInt ((float) getHeight() / scale * detail);

    base  = juce::Image (juce::Image::ARGB, w, h, false, juce::SoftwareImageType());
    shine = juce::Image (juce::Image::ARGB, w, h, false, juce::SoftwareImageType());
    {
        const float windowSize = (float) windowArt.getWidth() / (float) shineArt.getWidth();
        const Sampler still (windowArt, step * windowDetail * windowSize), glint (shineArt, step * windowDetail);
        juce::Image::BitmapData b (base, juce::Image::BitmapData::writeOnly), s (shine, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const float ax = (corner.x + ((float) x + 0.5f) * step - windowX) * windowDetail;
                const float ay = (corner.y + ((float) y + 0.5f) * step - windowY) * windowDetail;
                *pixels (b, x, y) = still.at (ax * windowSize, ay * windowSize);
                *pixels (s, x, y) = glint.at (ax, ay);
            }
    }
    picture = base.createCopy();

    // Each reel and roller is unrolled a little finer than the screen, so that turning it
    // is one quick look-up per pixel. Big windows on sharp screens need less extra, and
    // keeping the unrolled copies small keeps them quick to read.
    const float over = juce::jmin (2.5f, juce::jmax (1.25f, 2.8f / detail));
    const Sampler reel (reelArt, step * windowDetail / over), metal (metalArt, step * windowDetail / over),
                  roller (rollerArt, step * windowDetail / over);

    for (int i = 0; i < numTurning; ++i)
    {
        const auto& place = turning[i];
        const bool isReel = i < numReels;
        const float cell = (isReel ? 2.0f * reelRadius : rollerCell) * windowDetail;
        const float cellY = ((float) (isReel ? i : i - numReels) + 0.5f) * cell;
        const int rows = (int) std::ceil (place.radius * detail * over) + 1;
        const int angles = juce::jlimit (384, 65024, 64 * juce::roundToInt (twoPi * place.radius * detail * over / 64.0f));
        auto& texture = discs[i].texture;
        auto& dots = discs[i].dots;
        discs[i].angles = angles;
        discs[i].softer.clear();

        texture.resize ((size_t) (rows * angles));
        for (int a = 0; a < angles; ++a)
        {
            const float th = twoPi * (float) a / (float) angles, c = std::cos (th), s = std::sin (th);
            for (int row = 0; row < rows; ++row)
            {
                const float r = juce::jmin (place.radius - (isReel ? 0.6f : 0.0f), (float) row / (detail * over)) * windowDetail;
                const float x = cell * 0.5f + r * c, y = cellY + r * s;
                const auto p = isReel ? reel.at (x, y) : roller.at (x, y);
                texture[(size_t) (row * angles + a)] = { p.getBlue(), p.getGreen(), p.getRed(),
                                                         isReel ? metal.at (x, y).getGreen() : (juce::uint8) 0 };
            }
        }

        dots.clear();
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const float px = corner.x + ((float) x + 0.5f) * step - 0.5f, py = corner.y + ((float) y + 0.5f) * step - 0.5f;
                const float dx = px - place.x, dy = py - place.y;
                const float r = std::sqrt (dx * dx + dy * dy);
                const float edge = juce::jlimit (0.0f, 1.0f, (place.radius - r) * detail + 0.5f)
                                 * juce::jlimit (0.0f, 1.0f, (py - reelTop) * detail + 0.5f);
                if (edge <= 0.0f)
                    continue;
                const float turnPos = std::atan2 (dy, dx) / twoPi + 1.0f;
                dots.push_back ({ y * w + x, juce::jmin (rows - 1, juce::roundToInt (r * detail * over)) * angles,
                                     (juce::uint16) (juce::roundToInt (turnPos * (float) angles) % angles), toByte (edge * 255.0f) });
            }
    }
}

bool TapeMachine::advance (float seconds, bool running, float wobble)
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

    motor += seconds * (1.0f + 0.5f * wobble);
    const float uneven = 1.0f + 0.45f * wobble * (0.7f * std::sin (twoPi * 0.55f * motor) + 0.3f * std::sin (twoPi * 1.31f * motor));
    const float step = seconds * speed * uneven;

    // Everything turns as fast as the tape pulls it round.
    for (int i = 0; i < numTurning; ++i)
    {
        auto& t = discs[i].turn;
        t += turning[i].direction * tapeSpeed * step / (twoPi * turning[i].tapeRadius);
        t -= std::floor (t);
    }
    tapePosition = std::fmod (tapePosition + tapeSpeed * step, 1.02e4f);
    return true;
}

void TapeMachine::turnBy (int disc, float turns, float blur)
{
    auto& d = discs[disc];
    d.turn += turns;
    d.turn -= std::floor (d.turn);
    d.blur = std::abs (blur);
}

void TapeMachine::moveTape (float panelPixels, float multiple)
{
    tapePosition = std::fmod (tapePosition + panelPixels, 1.02e4f);
    glintStrength = 1.0f - smoothstep (1.5f, 5.0f, multiple);        // too fast to see
}

void TapeMachine::rest (bool forgetBlur)
{
    speed = 0.0f;
    glintStrength = 1.0f;
    for (auto& d : discs)
    {
        d.blur = 0.0f;
        if (forgetBlur)
            d.softer = {};
    }
}

void TapeMachine::copyTurnsFrom (const TapeMachine& other)
{
    for (int i = 0; i < numTurning; ++i)
        discs[i].turn = other.discs[i].turn;
}

// Copies of each unrolled surface, smeared along the way it turns.
void TapeMachine::prepareToBlur()
{
    for (auto& d : discs)
    {
        if (! d.softer.empty() || d.texture.empty())
            continue;
        const std::vector<Texel>* from = &d.texture;
        d.softer.resize (6);
        for (auto& to : d.softer)
        {
            to.resize (from->size() / 2);
            const auto* in = from->data();
            for (size_t i = 0; i < to.size(); ++i, in += 2)
            {
                auto mean = [] (int a, int b) { return (juce::uint8) ((a + b + 1) / 2); };
                to[i] = { mean (in[0].b, in[1].b), mean (in[0].g, in[1].g), mean (in[0].r, in[1].r), mean (in[0].shiny, in[1].shiny) };
            }
            from = &to;
        }
    }
}

void TapeMachine::render()
{
    if (picture.isNull())
        return;

    const int w = picture.getWidth(), h = picture.getHeight();
    {
        const juce::Image::BitmapData src (base, juce::Image::BitmapData::readOnly), glints (shine, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData dst (picture, juce::Image::BitmapData::readWrite);
        const auto* in = pixels (src, 0, 0);
        const auto* gl = pixels (glints, 0, 0);
        auto* out = pixels (dst, 0, 0);
        jassert (src.lineStride == w * 4 && dst.lineStride == w * 4 && glints.lineStride == w * 4);

        // Clean slate for the tape below the reels.
        const int top = juce::jlimit (0, h, (int) ((555.0f - corner.y) * detail));
        const int bottom = juce::jlimit (0, h, (int) ((moving.y + moving.h - corner.y) * detail));
        std::copy (in + top * w, in + bottom * w, out + top * w);

        for (const auto& disc : discs)
        {
            // Turning clockwise by t shows, at each angle, what used to be t earlier.
            const int angles = disc.angles, offset = juce::jlimit (0, angles - 1, (int) (disc.turn * (float) angles));
            const auto* tex = disc.texture.data();

            // A fast reel is a smear: six looks at a softer copy, spread over the blur.
            const float smear = juce::jmin (0.5f, disc.blur) * (float) angles;
            const bool blurred = smear > 2.0f && ! disc.softer.empty();
            int level = -1, taps[6] {};
            if (blurred)
            {
                while (level + 1 < (int) disc.softer.size() && (float) (4 << (level + 1)) * 2.0f <= smear * 0.8f) ++level;
                if (level >= 0) tex = disc.softer[(size_t) level].data();
                for (int k = 0; k < 6; ++k)
                    taps[k] = juce::roundToInt (smear * ((float) k - 2.5f) / 6.0f) + angles;
            }

            for (const auto& d : disc.dots)
            {
                int a = d.angle - offset;
                if (a < 0) a += angles;
                Texel t;
                if (blurred)
                {
                    int r = 3, gr = 3, b = 3, sh = 3;
                    for (const int tap : taps)
                    {
                        const auto& q = tex[(d.row >> (level + 1)) + (((a + tap) % angles) >> (level + 1))];
                        r += q.r; gr += q.g; b += q.b; sh += q.shiny;
                    }
                    t = { (juce::uint8) (b / 6), (juce::uint8) (gr / 6), (juce::uint8) (r / 6), (juce::uint8) (sh / 6) };
                }
                else
                {
                    t = tex[d.row + a];
                }
                const auto& light = in[d.target];
                const auto& glint = gl[d.target];

                // still light x turning metal (128 means "as lit"), plus glints where it is shiny
                auto lit = [&t, &d] (juce::uint32 l, juce::uint32 m, juce::uint32 s)
                {
                    juce::uint32 v = juce::jmin (255u, ((l * m) >> 7) + ((s * t.shiny) >> 8));
                    if (d.edge < 255) v = (v * d.edge + l * (255u - d.edge)) / 255u;
                    return (juce::uint8) v;
                };
                out[d.target].setARGB (255, lit (light.getRed(), t.r, glint.getRed()), lit (light.getGreen(), t.g, glint.getGreen()),
                                       lit (light.getBlue(), t.b, glint.getBlue()));
            }
        }
    }

    if (! threaded || glintStrength <= 0.0f)
        return;

    // Glints and scuffs riding along the tape, past every roller.
    juce::Graphics g (picture);
    g.addTransform (juce::AffineTransform::translation (-corner.x + 0.5f, -corner.y + 0.5f).scaled (detail));
    juce::Path bright, dark;
    constexpr float spacing = 34.0f;
    const TapePoint* last = nullptr;
    float along = 0.0f;
    for (const auto& p : tapePath)
    {
        if (last != nullptr && last->visible && p.visible)
        {
            const float at = std::fmod (along - tapePosition + 1.02e4f, spacing);       // 10200 is a whole number of spacings
            if (at < 9.0f)                       bright.addLineSegment ({ last->x, last->y, p.x, p.y }, 1.5f);
            else if (at > 16.0f && at < 23.0f)   dark.addLineSegment ({ last->x, last->y, p.x, p.y }, 1.8f);
        }
        last = &p;
        along += 2.0f;
    }
    g.setColour (juce::Colour (205, 150, 105).withAlpha (0.30f * glintStrength));
    g.fillPath (bright);
    g.setColour (juce::Colours::black.withAlpha (0.40f * glintStrength));
    g.fillPath (dark);
}

void TapeMachine::paint (juce::Graphics& g)
{
    // A new screen or window size is picked up at the next tick; until then stretch.
    screenScale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (picture.isNull())
        matchScreen();

    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    g.drawImageTransformed (picture, juce::AffineTransform::scale ((float) getWidth()  / (float) picture.getWidth(),
                                                                   (float) getHeight() / (float) picture.getHeight()));
}

// ---- Editor -----------------------------------------------------------------

TapeShtEditor::TapeShtEditor (TapeShtProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    setOpaque (true);

    panelArt  = load (BinaryData::panel_jpg,  BinaryData::panel_jpgSize);
    ringArt   = load (BinaryData::rings_jpg,  BinaryData::rings_jpgSize);
    capArt    = load (BinaryData::caps_jpg,   BinaryData::caps_jpgSize);
    handleArt = load (BinaryData::slider_jpg, BinaryData::slider_jpgSize);
    titleArt  = load (BinaryData::title_png,  BinaryData::title_pngSize);
    radioArt    = load (BinaryData::radio_png,    BinaryData::radio_pngSize);
    radioLitArt = load (BinaryData::radiolit_jpg, BinaryData::radiolit_jpgSize);
    std::fill (std::begin (shown), std::end (shown), 99.0f);

    addAndMakeVisible (machine);
    addAndMakeVisible (presetBar);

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

    for (int i = 0; i < 2; ++i)
    {
        radioKnobs[i].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        radioKnobs[i].setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        radioKnobs[i].setMouseDragSensitivity (220);
        setUp (radioKnobs[i], radioIds[i], attachments[numKnobs + 1 + i]);
        radioKnobs[i].setVisible (false);
    }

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
    addChildComponent (sceneLayer);

    refresh();

    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (viewW / viewH);
        c->setSizeLimits (560, juce::roundToInt (560.0f * viewH / viewW), (int) viewW, (int) viewH);
    }
    setSize (880, juce::roundToInt (880.0f * viewH / viewW));

    lastTick = juce::Time::getMillisecondCounter();
    watcher.start (readCode(), lastTick * 0.001);
    startTimerHz (30);
}

TapeShtEditor::~TapeShtEditor()
{
    stopTimer();
    putKnobsBack();          // if the window is closed in the middle of the scene
    for (auto& k : knobs) k.setLookAndFeel (nullptr);
    for (auto& k : radioKnobs) k.setLookAndFeel (nullptr);
    aggression.setLookAndFeel (nullptr);
}

void TapeShtEditor::timerCallback()
{
    // While the window is being dragged the old picture is stretched; it is made
    // afresh once the size settles.
    const bool settled = getWidth() == lastWidth;
    lastWidth = getWidth();
    if (settled)
        matchScreen();
    refresh();

    const auto now = juce::Time::getMillisecondCounter();
    const float seconds = juce::jmin (0.1f, (float) (now - lastTick) * 0.001f);
    lastTick = now;

    if (scene != nullptr)
    {
        // A computer that can't keep up plays it slower rather than jumping.
        stepScene (juce::jmin (0.1f, seconds));
        return;
    }
    if (watcher.update (readCode(), now * 0.001, juce::Component::isMouseButtonDownAnywhere()))
    {
        startScene();
        return;
    }

    const bool moved = machine.advance (seconds, songIsRolling(), processor.apvts.getRawParameterValue (ParamIDs::wobble)->load());
    if (settled && machine.matchScreen())
        machine.repaint();
    else if (moved && (renderTime < 0.010 || (skipFrame = ! skipFrame) == false))
    {
        // On a slow computer with a huge window, every other frame is enough.
        const auto start = juce::Time::getHighResolutionTicks();
        machine.render();
        renderTime += 0.1 * (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) - renderTime);
        machine.repaint (machine.getMovingArea());
    }
}

bool TapeShtEditor::songIsRolling()
{
    // Some hosts simply stop sending audio when the song stops.
    const auto now = juce::Time::getMillisecondCounter();
    const auto blocks = processor.getBlockCount();
    if (blocks != lastBlockCount)
    {
        lastBlockCount = blocks;
        lastBlockTime = now;
    }
    return processor.isSongPlaying() && blocks != 0 && now - lastBlockTime < 300;
}

void TapeShtEditor::shrinkFace (juce::Image& target) const
{
    const int w = target.getWidth(), h = target.getHeight();
    const float sx = (float) face.getWidth() / (float) w, sy = (float) face.getHeight() / (float) h;
    const Sampler in (face, sx);
    juce::Image::BitmapData out (target, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            *pixels (out, x, y) = in.at (((float) x + 0.5f) * sx, ((float) y + 0.5f) * sy);
}

// Lays a picture of the Radio's corner over the face, fading out towards its edges.
void TapeShtEditor::layFilmOnFace (const juce::Image& film, float strength)
{
    const auto box = facePixels (radio);
    const Sampler in (film, artDetail / detail);
    juce::Image::BitmapData out (face, box.getX(), box.getY(), box.getWidth(), box.getHeight(), juce::Image::BitmapData::readWrite);
    for (int y = 0; y < box.getHeight(); ++y)
        for (int x = 0; x < box.getWidth(); ++x)
        {
            const float px = ((float) (box.getX() + x) + 0.5f) / detail + viewX - radio.x, py = ((float) (box.getY() + y) + 0.5f) / detail + viewY - radio.y;
            const float fromEdge = juce::jmin (px, radio.w - px, juce::jmin (py, radio.h - py));
            const float a = strength * smoothstep (0.0f, 5.0f, fromEdge);
            auto& d = *pixels (out, x, y);
            d = blend (d, in.at (px * artDetail, py * artDetail), a);
        }
    repaintFace (box);
}

void TapeShtEditor::matchScreen()
{
    const float wanted = juce::jmin (artDetail, (float) getWidth() / viewW * screenScale);
    if (getWidth() <= 0 || std::abs (wanted - detail) < 0.0005f)
        return;

    detail = wanted;
    const float step = 1.0f / detail;

    // The part of a picture that lands on these face pixels. (left, top) is the panel
    // position of the picture's corner.
    auto resample = [step] (const juce::Image& art, juce::Rectangle<int> area, float left, float top)
    {
        juce::Image result (juce::Image::ARGB, area.getWidth(), area.getHeight(), false, juce::SoftwareImageType());
        const Sampler in (art, step * artDetail);
        juce::Image::BitmapData out (result, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < area.getHeight(); ++y)
            for (int x = 0; x < area.getWidth(); ++x)
                *pixels (out, x, y) = in.at ((viewX - left + ((float) (area.getX() + x) + 0.5f) * step) * artDetail,
                                             (viewY - top  + ((float) (area.getY() + y) + 0.5f) * step) * artDetail);
        return result;
    };

    panel = resample (panelArt, { juce::roundToInt (viewW * detail), juce::roundToInt (viewH * detail) }, 0.0f, 0.0f);
    face = panel.createCopy();
    for (int i = 0; i < numKnobs; ++i)
    {
        const auto box = ringBox (i);
        rings[i] = resample (ringArt, facePixels (box), box.x - (float) (i * ringCrop), box.y);
    }
    radioStill = resample (radioArt, facePixels (radio), radio.x, radio.y);
    radioLit   = resample (radioLitArt, facePixels (radio), radio.x, radio.y);
    titleInk = resample (titleArt, facePixels (title), title.x, title.y);
    caps   = std::make_unique<Sampler> (capArt,    step * capDetail);
    radioCaps = std::make_unique<Sampler> (capArt, step * capDetail / radioSize);
    handle = std::make_unique<Sampler> (handleArt, step * handleDetail);

    std::fill (std::begin (shown), std::end (shown), 99.0f);
    shownMode = -1;
    shownRadio[2] = 99.0f;
    refresh();
    repaint();
}

void TapeShtEditor::refresh()
{
    presetBar.refresh();
    if (scene == nullptr)
    {
        const bool there = processor.showsRadio() || radioThere > 0.0f;     // never vanishes under somebody's hand
        radioThere = there ? 1.0f : 0.0f;
        for (int i = 0; i < 2; ++i)
            if (radioKnobs[i].isVisible() != there)
            {
                radioKnobs[i].setVisible (there);
                radioKnobs[i].setTitle (processor.apvts.getParameter (radioIds[i])->getName (64));
            }
    }
    if (face.isNull())
        return;

    bool turned = false;
    for (int i = 0; i < numKnobs; ++i)
    {
        const float v = processor.apvts.getRawParameterValue (knobIds[i])->load();
        if (std::abs (v - shown[i]) > 0.0005f)
        {
            shown[i] = v;
            turned = true;
            drawKnob (i, v);
            if (i == numKnobs - 1)
                shownMode = -1;             // the words sit partly on this ring's glow
        }
    }

    if (turned)
        drawTitle();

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

    const float radioNow[3] = { processor.apvts.getRawParameterValue (radioIds[0])->load(),
                                processor.apvts.getRawParameterValue (radioIds[1])->load(), radioThere };
    bool changed = false;
    for (int i = 0; i < 3; ++i)
    {
        changed = changed || (std::abs (radioNow[i] - shownRadio[i]) > 0.0005f && (i == 2 || radioThere > 0.0f));
        if (i == 2 || radioThere > 0.0f) shownRadio[i] = radioNow[i];
    }
    if (changed)
        drawRadio();
}

// Redraws one knob: its light, then the turned cap on top.
void TapeShtEditor::drawKnob (int index, float value)
{
    const bool twoWay = index == 1;                 // Color: dark <- middle -> bright
    const float amount = std::abs (value);
    const float turned = twoWay ? 0.5f * value : value - 0.5f;     // -0.5 .. 0.5 of the knob's travel

    const auto box = facePixels (ringBox (index));
    const auto colour = twoWay && value < 0 ? darkSide : ringColours[index];
    const float brightness = 0.5f + 0.5f * amount;

    {
        const juce::Image::BitmapData still (panel, box.getX(), box.getY(), box.getWidth(), box.getHeight());
        const juce::Image::BitmapData lit (rings[index], juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData out (face, box.getX(), box.getY(), box.getWidth(), box.getHeight(), juce::Image::BitmapData::readWrite);
        const float spin = turned * twoPi * 0.75f, c = std::cos (spin), sn = std::sin (spin);

        for (int y = 0; y < box.getHeight(); ++y)
            for (int x = 0; x < box.getWidth(); ++x)
            {
                const auto& s = *pixels (still, x, y);
                float r = s.getRed(), g = s.getGreen(), b = s.getBlue();

                const float px = viewX + ((float) (box.getX() + x) + 0.5f) / detail - 0.5f, py = viewY + ((float) (box.getY() + y) + 0.5f) / detail - 0.5f;
                const float cx = px - capCentre[index].x, cy = py - capCentre[index].y;
                const float cr = std::sqrt (cx * cx + cy * cy);
                const float edge = juce::jlimit (0.0f, 1.0f, (capRadius - cr) * detail + 0.5f);

                if (edge > 0.0f)
                {
                    // still light x turning metal (128 means "as lit")
                    const auto t = caps->at ((capCell * 0.5f + cx * c + cy * sn) * capDetail,
                                             (capCell * ((float) index + 0.5f) - cx * sn + cy * c) * capDetail);
                    auto apply = [edge] (float light, float metal) { return light * (1.0f + edge * (metal / 128.0f - 1.0f)); };
                    r = apply (r, t.getRed());
                    g = apply (g, t.getGreen());
                    b = apply (b, t.getBlue());
                }
                else if (amount > 0.0f)
                {
                    const float dx = px - ringCentre[index].x, dy = py - ringCentre[index].y;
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

                    const float zone = smoothstep (68.5f, 71.0f, cr) * (1.0f - smoothstep (112.0f, 120.0f, rr));
                    const float m = on * zone;
                    if (m > 0.0f)
                    {
                        const auto& l = *pixels (lit, x, y);
                        float lr = l.getRed(), lg = l.getGreen(), lb = l.getBlue();
                        if (twoWay)
                        {
                            // Swap the design's blue light for this side's colour.
                            // The dark side drops the white in it too, so the blue stays rich.
                            const float white = juce::jmin (lr, lg, lb), light = 1.3f * (juce::jmax (lr, lg, lb) - white);
                            const float keep = value < 0 ? 0.25f : 1.0f;
                            lr = keep * white + light * colour.getFloatRed();
                            lg = keep * white + light * colour.getFloatGreen();
                            lb = keep * white + light * colour.getFloatBlue();
                        }
                        const float gain = brightness * (1.0f + 0.25f * amount);
                        const float glow = amount * (0.55f * std::exp (-off * off / 30.0f) + 0.26f * std::exp (-off / 11.0f));
                        auto mixIn = [&] (float dark, float bright, float tint)
                        {
                            const float v = dark + m * (juce::jmax (dark * 0.8f, bright * gain) - dark);
                            return v + (255.0f - v) * m * glow * tint / 255.0f;
                        };
                        r = mixIn (r, lr, colour.getRed());
                        g = mixIn (g, lg, colour.getGreen());
                        b = mixIn (b, lb, colour.getBlue());
                    }
                }
                pixels (out, x, y)->setARGB (255, toByte (r), toByte (g), toByte (b));
            }
    }

    // The orange pointer, set into the metal.
    juce::Graphics g (face);
    g.addTransform (toFace (detail));
    const auto spin = juce::AffineTransform::rotation (turned * twoPi * 0.75f)
                          .translated (capCentre[index].x, capCentre[index].y);
    juce::Path mark, shade, glint;
    shade.addRoundedRectangle (-3.1f, -51.6f, 6.2f, 27.7f, 3.0f);
    mark.addRoundedRectangle (-2.2f, -50.7f, 4.4f, 25.9f, 2.1f);
    glint.addRoundedRectangle (-1.3f, -49.6f, 1.0f, 23.7f, 0.5f);
    g.setColour (juce::Colour (28, 10, 4).withAlpha (0.75f));
    g.fillPath (shade, spin);
    g.setColour (juce::Colour (232, 92, 22));
    g.fillPath (mark, spin);
    g.setColour (juce::Colour (255, 176, 110).withAlpha (0.55f));
    g.fillPath (glint, spin);

    repaintFace (box);
}

// The Radio's corner: its two small knobs are lit and turned the same way as the big ones.
void TapeShtEditor::drawRadio()
{
    const auto box = facePixels (radio);
    if (box.isEmpty())
        return;

    const float there = shownRadio[2];
    const juce::Image::BitmapData bare (panel, box.getX(), box.getY(), box.getWidth(), box.getHeight());
    if (there <= 0.0f)
    {
        juce::Image::BitmapData out (face, box.getX(), box.getY(), box.getWidth(), box.getHeight(), juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < box.getHeight(); ++y)
            std::copy (pixels (bare, 0, y), pixels (bare, 0, y) + box.getWidth(), pixels (out, 0, y));
        repaintFace (box);
        return;
    }
    juce::Image work = radioStill.createCopy();
    {
        struct Small { float amount, sign, c, s, row, ringRadius; bool twoWay; };
        Small small[2];
        juce::AffineTransform spin[2];
        for (int i = 0; i < 2; ++i)
        {
            const bool twoWay = i == 1;
            const float v = shownRadio[i], turned = twoWay ? 0.5f * v : v - 0.5f;
            const float turn = turned * twoPi * 0.75f, twist = turn + (twoWay ? -0.8f : 1.9f);   // the metal's own marks, so they aren't twins of the big ones
            small[i] = { std::abs (v), v < 0 ? -1.0f : 1.0f, std::cos (twist), std::sin (twist), twoWay ? 2.5f : 0.5f, ringRadius[twoWay ? 2 : 0], twoWay };
            spin[i] = juce::AffineTransform::rotation (turn).scaled (radioSize).translated (radioCentre[i].x, radioCentre[i].y);
        }

        {
            const juce::Image::BitmapData lit (radioLit, juce::Image::BitmapData::readOnly);
            juce::Image::BitmapData out (work, juce::Image::BitmapData::readWrite);
            for (int y = 0; y < box.getHeight(); ++y)
                for (int x = 0; x < box.getWidth(); ++x)
                {
                    const float px = viewX + ((float) (box.getX() + x) + 0.5f) / detail - 0.5f, py = viewY + ((float) (box.getY() + y) + 0.5f) / detail - 0.5f;
                    const int i = px < 0.5f * (radioCentre[0].x + radioCentre[1].x) ? 0 : 1;
                    const auto& k = small[i];
                    const float dx = (px - radioCentre[i].x) / radioSize, dy = (py - radioCentre[i].y) / radioSize;      // as if full size
                    const float rr = std::sqrt (dx * dx + dy * dy);
                    if (rr > 120.0f)
                        continue;

                    auto& d = *pixels (out, x, y);
                    float r = d.getRed(), g = d.getGreen(), b = d.getBlue();
                    const float edge = juce::jlimit (0.0f, 1.0f, (capRadius - rr) * detail * radioSize + 0.5f);
                    if (edge > 0.0f)
                    {
                        const auto t = radioCaps->at ((capCell * 0.5f + dx * k.c + dy * k.s) * capDetail, (capCell * k.row - dx * k.s + dy * k.c) * capDetail);
                        auto apply = [edge] (float light, float metal) { return light * (1.0f + edge * (metal / 128.0f - 1.0f)); };
                        r = apply (r, t.getRed());
                        g = apply (g, t.getGreen());
                        b = apply (b, t.getBlue());
                    }
                    if (k.amount > 0.0f && edge < 1.0f)
                    {
                        const float off = std::abs (rr - k.ringRadius);
                        const float fromTop = juce::radiansToDegrees (std::atan2 (dx, -dy));
                        const float at = k.twoWay ? fromTop * k.sign : fromTop + 180.0f, reach = k.amount * (k.twoWay ? 180.0f : 360.0f);
                        const float soft = 5.0f + 14.0f * smoothstep (3.0f, 20.0f, off);
                        float on = smoothstep (at - soft, at + soft, reach * (1.0f + soft / 180.0f));
                        if (k.twoWay)
                            on *= smoothstep (-soft, soft, at) * (1.0f - smoothstep (180.0f - soft, 180.0f + soft * 0.3f, at));
                        else
                            on *= smoothstep (-soft * 0.5f, soft * 0.5f, at) + smoothstep (360.0f - soft, 360.0f, reach) * (1.0f - smoothstep (0.0f, soft * 0.5f, at));

                        const float m = juce::jmin (1.0f, on) * smoothstep (68.5f, 71.0f, rr) * (1.0f - smoothstep (112.0f, 120.0f, rr));
                        const float inside = juce::jlimit (0.0f, 1.0f, (92.3f - rr) * detail * radioSize + 0.5f);
                        const auto& l = *pixels (lit, x, y);
                        const float gain = (0.5f + 0.5f * k.amount) * (1.0f + 0.25f * k.amount);
                        const float glow = k.amount * (0.55f * std::exp (-off * off / 30.0f) + 0.26f * std::exp (-off / 11.0f));
                        const float spill = m * juce::jmin (1.0f, k.amount * 0.75f * std::exp (-juce::jmax (rr - 91.0f, 0.0f) / 9.0f)) * 70.0f;
                        auto light = [&] (float dark, float bright, float tint)
                        {
                            const float v = dark + m * (juce::jmax (dark * 0.8f, bright * gain) - dark);
                            const float ring = v + (255.0f - v) * m * glow * tint;
                            const float metal = dark + spill * tint;             // green cast on the panel around it
                            return metal + inside * (ring - metal);
                        };
                        r = light (r, l.getRed(),   radioGreen.getFloatRed());
                        g = light (g, l.getGreen(), radioGreen.getFloatGreen());
                        b = light (b, l.getBlue(),  radioGreen.getFloatBlue());
                    }
                    d.setARGB (255, toByte (r), toByte (g), toByte (b));
                }
        }

        juce::Graphics g (work);
        g.addTransform (toFace (detail).translated (-(float) box.getX(), -(float) box.getY()));
        juce::Path shade, mark, glint;
        shade.addRoundedRectangle (-3.6f, -52.0f, 7.2f, 28.5f, 3.4f);
        mark.addRoundedRectangle (-2.7f, -51.1f, 5.4f, 26.7f, 2.6f);
        glint.addRoundedRectangle (-1.6f, -49.8f, 1.2f, 24.0f, 0.6f);
        for (const auto& s : spin)
        {
            g.setColour (juce::Colour (28, 10, 4).withAlpha (0.75f));
            g.fillPath (shade, s);
            g.setColour (juce::Colour (232, 92, 22));
            g.fillPath (mark, s);
            g.setColour (juce::Colour (255, 176, 110).withAlpha (0.55f));
            g.fillPath (glint, s);
        }
    }

    const juce::Image::BitmapData in (work, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData out (face, box.getX(), box.getY(), box.getWidth(), box.getHeight(), juce::Image::BitmapData::readWrite);
    for (int y = 0; y < box.getHeight(); ++y)
        for (int x = 0; x < box.getWidth(); ++x)
            *pixels (out, x, y) = blend (*pixels (bare, x, y), *pixels (in, x, y), there);
    repaintFace (box);
}

// Colours the title's paint towards whichever knobs are up.
void TapeShtEditor::drawTitle()
{
    const auto box = facePixels (title);
    const int w = box.getWidth(), h = box.getHeight();
    {
        const juce::Image::BitmapData still (panel, box.getX(), box.getY(), w, h), ink (titleInk, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData out (face, box.getX(), box.getY(), w, h, juce::Image::BitmapData::readWrite);

        for (int x = 0; x < w; ++x)
        {
            float weight[numKnobs], total = 0.0f, r = 0.0f, g = 0.0f, b = 0.0f;
            titleWeights (viewX + (float) (box.getX() + x) / detail, weight);
            for (int i = 0; i < numKnobs; ++i)
            {
                const float amount = weight[i] * std::abs (shown[i]);
                const auto colour = i == 1 && shown[i] < 0 ? darkSide : ringColours[i];
                total += amount;
                r += amount * colour.getFloatRed();
                g += amount * colour.getFloatGreen();
                b += amount * colour.getFloatBlue();
            }
            if (total > 0.0f) { r /= total; g /= total; b /= total; }
            // Coloured paint looks darker than white paint, so light it up a little.
            const float strength = juce::jmin (1.0f, total), lift = 1.6f;

            for (int y = 0; y < h; ++y)
            {
                const auto& s = *pixels (still, x, y);
                const float m = strength * (float) pixels (ink, x, y)->getGreen() / 255.0f;
                auto tint = [m, lift] (float paint, float c) { return toByte (paint + m * (juce::jmin (255.0f, paint * c * lift) - paint)); };
                pixels (out, x, y)->setARGB (255, tint (s.getRed(), r), tint (s.getGreen(), g), tint (s.getBlue(), b));
            }
        }
    }
    repaintFace (box);
}

void TapeShtEditor::drawSlider (float value)
{
    const auto area = facePixels (slider);
    const float x = slotX0 + value * (slotX1 - slotX0);
    {
        juce::Graphics g (face);
        g.drawImage (panel, area.getX(), area.getY(), area.getWidth(), area.getHeight(),
                     area.getX(), area.getY(), area.getWidth(), area.getHeight());
        g.addTransform (toFace (detail));
        for (int i = 0; i < 6; ++i)      // soft shadow
        {
            g.setColour (juce::Colours::black.withAlpha (0.10f));
            g.fillRoundedRectangle (juce::Rectangle<float> (36.0f + (float) i * 2.0f, 60.0f + (float) i * 2.0f).withCentre ({ x, slotY + 4.0f }), 13.0f);
        }
    }

    const auto spot = facePixels ({ x - handleW * 0.5f - 1.0f, slotY - handleH * 0.5f - 1.0f, handleW + 3.0f, handleH + 3.0f });
    {
        juce::Image::BitmapData out (face, spot.getX(), spot.getY(), spot.getWidth(), spot.getHeight(), juce::Image::BitmapData::readWrite);
        for (int py = 0; py < spot.getHeight(); ++py)
            for (int px = 0; px < spot.getWidth(); ++px)
            {
                const float dx = viewX + ((float) (spot.getX() + px) + 0.5f) / detail - 0.5f - x;
                const float dy = viewY + ((float) (spot.getY() + py) + 0.5f) / detail - 0.5f - slotY;
                const float qx = std::abs (dx) - handleW * 0.5f + handleCorner, qy = std::abs (dy) - handleH * 0.5f + handleCorner;
                const float outside = std::hypot (juce::jmax (qx, 0.0f), juce::jmax (qy, 0.0f)) + juce::jmin (juce::jmax (qx, qy), 0.0f) - handleCorner;
                const float cover = juce::jlimit (0.0f, 1.0f, 0.5f - outside * detail);
                if (cover <= 0.0f)
                    continue;
                const auto t = handle->at ((handleCellW * 0.5f + dx) * handleDetail, (handleCellH * 0.5f + dy) * handleDetail);
                auto& d = *pixels (out, px, py);
                auto mix = [cover] (float under, float over) { return toByte (under + cover * (over - under)); };
                d.setARGB (255, mix (d.getRed(), t.getRed()), mix (d.getGreen(), t.getGreen()), mix (d.getBlue(), t.getBlue()));
            }
    }
    repaintFace (area);
}

void TapeShtEditor::drawModeWords (int selected)
{
    // Repaint the ring first: it puts back the plain words.
    drawKnob (numKnobs - 1, shown[numKnobs - 1]);

    const juce::Image::BitmapData still (panel, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData out (face, juce::Image::BitmapData::readWrite);

    for (int i = 0; i < 3; ++i)
    {
        const auto w = facePixels (modeWords[i]);
        for (int y = w.getY(); y < w.getBottom(); ++y)
            for (int x = w.getX(); x < w.getRight(); ++x)
            {
                const auto& s = *pixels (still, x, y);
                const float level = (s.getRed() + s.getGreen() + s.getBlue()) / 3.0f;
                const float dx = viewX + ((float) x + 0.5f) / detail - 0.5f - ringCentre[3].x, dy = viewY + ((float) y + 0.5f) / detail - 0.5f - ringCentre[3].y;
                const float clear = smoothstep (91.0f, 93.0f, std::sqrt (dx * dx + dy * dy));   // not the ring itself
                const float ink = clear * smoothstep (45.0f, 115.0f, level);
                auto& d = *pixels (out, x, y);
                const auto word = i == selected ? juce::Colour (250, 226, 60) : juce::Colour (s.getRed(), s.getGreen(), s.getBlue());
                auto mix = [ink] (float under, float over) { return toByte (under + ink * (over - under)); };
                d.setARGB (255, mix (d.getRed(), word.getRed()), mix (d.getGreen(), word.getGreen()), mix (d.getBlue(), word.getBlue()));
            }
        repaintFace (w);
    }
}

juce::AffineTransform TapeShtEditor::toView() const
{
    return juce::AffineTransform::translation (-viewX, -viewY).scaled ((float) getWidth() / viewW, (float) getHeight() / viewH);
}

juce::Rectangle<int> TapeShtEditor::facePixels (Area area) const
{
    return juce::Rectangle<float> ((area.x - viewX) * detail, (area.y - viewY) * detail, area.w * detail, area.h * detail)
               .getSmallestIntegerContainer().getIntersection (panel.getBounds());
}

void TapeShtEditor::repaintFace (juce::Rectangle<int> area)
{
    faceChanged = true;
    repaint (area.toFloat().transformedBy (juce::AffineTransform::scale ((float) getWidth()  / (float) face.getWidth(),
                                                                         (float) getHeight() / (float) face.getHeight()))
                 .getSmallestIntegerContainer().expanded (1));
}

void TapeShtEditor::paint (juce::Graphics& g)
{
    // A new screen or window size is picked up at the next tick; until then stretch.
    screenScale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (face.isNull())
        matchScreen();

    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    drawKnocked (g, *this, face);
}

void TapeShtEditor::resized()
{
    const auto view = toView();
    auto place = [&view] (juce::Component& c, juce::Rectangle<float> area) { c.setBounds (area.transformedBy (view).toNearestInt()); };

    // The machine is drawn at a little under its full size, round its own middle.
    const auto shrink = juce::AffineTransform::scale (machineSize, machineSize, machineMiddle.x, machineMiddle.y);
    place (machine, juce::Rectangle<float> (Layout::machine.x, Layout::machine.y, Layout::machine.w, Layout::machine.h).transformedBy (shrink));
    machine.setView ((float) getWidth() / viewW * machineSize,
                     machine.getPosition().toFloat().transformedBy (view.inverted()).transformedBy (shrink.inverted()));
    sceneLayer.setBounds (getLocalBounds());
    place (presetBar, { Layout::presetBar.x, Layout::presetBar.y, Layout::presetBar.w, Layout::presetBar.h });

    for (int i = 0; i < numKnobs; ++i)
        place (knobs[i], juce::Rectangle<float> (180.0f, 176.0f).withCentre ({ ringCentre[i].x, ringCentre[i].y - (i == 3 ? 4.0f : 0.0f) }));

    const float pad = 27.0f;
    for (int i = 0; i < 2; ++i)
        place (radioKnobs[i], juce::Rectangle<float> (96.0f, 96.0f).withCentre ({ radioCentre[i].x + 0.5f, radioCentre[i].y + 0.5f }));
    place (aggression, { slotX0 - pad, 802.0f, slotX1 - slotX0 + 2.0f * pad, 84.0f });
    for (int i = 0; i < 3; ++i)
        place (words[i], { modeWords[i].x, modeWords[i].y, modeWords[i].w, modeWords[i].h });
}

// ---- Preset bar -------------------------------------------------------------

void TapeShtEditor::PresetBar::refresh()
{
    const auto text = proc.getProgramName (proc.getCurrentProgram()) + (proc.presetIsModified() ? " *" : "");
    if (text != shownText)
    {
        shownText = text;
        repaint();
    }
}

void TapeShtEditor::PresetBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float h = r.getHeight(), corner = h * 0.2f, line = juce::jmax (1.0f, h * 0.035f);

    // A slot cut into the metal: dark inside, light catching the lower lip.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff070707), 0.0f, r.getY(), juce::Colour (0xff161514), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, corner);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff000000), 0.0f, r.getY(), juce::Colour (0xff5a5048), 0.0f, r.getBottom(), false));
    g.drawRoundedRectangle (r, corner, line);

    const auto left = r.removeFromLeft (h), right = r.removeFromRight (h);
    auto arrow = [&g, h] (juce::Rectangle<float> area, float direction)
    {
        const auto c = area.getCentre();
        const float s = h * 0.17f;
        juce::Path p;
        p.addTriangle (c.x - direction * s * 0.7f, c.y - s, c.x - direction * s * 0.7f, c.y + s, c.x + direction * s * 0.8f, c.y);
        g.fillPath (p);
    };
    g.setColour (juce::Colour (0xffd8641e));
    arrow (left, -1.0f);
    arrow (right, 1.0f);

    g.setColour (juce::Colour (0xffc9c2ba));
    g.setFont (juce::FontOptions (h * 0.50f, juce::Font::bold));
    g.drawFittedText (shownText, r.toNearestInt(), juce::Justification::centred, 1);
}

void TapeShtEditor::PresetBar::mouseDown (const juce::MouseEvent& e)
{
    if (e.x < getHeight())                    step (-1);
    else if (e.x > getWidth() - getHeight())  step (+1);
    else                                      showMenu();
}

void TapeShtEditor::PresetBar::step (int delta)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
    refresh();
}

void TapeShtEditor::PresetBar::showMenu()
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
