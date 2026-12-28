#include "Stage.h"
#include "ReliantLogo.h"
#include <BinaryData.h>

namespace
{
float blend (float a, float b, float t) { return a + (b - a) * t; }
float ease (float t) { t = juce::jlimit (0.0f, 1.0f, t); return t * t * (3 - 2 * t); }
juce::Colour colour (float r, float g, float b, float a = 1) { return juce::Colour::fromFloatRGBA (r / 255, g / 255, b / 255, a); }
}

juce::Font Look::font (float size, bool bold, float spacing)
{
    static const auto medium = juce::Typeface::createSystemTypefaceFor (BinaryData::InterDisplayMedium_otf, BinaryData::InterDisplayMedium_otfSize);
    static const auto semi = juce::Typeface::createSystemTypefaceFor (BinaryData::InterDisplaySemiBold_otf, BinaryData::InterDisplaySemiBold_otfSize);
    return juce::Font (juce::FontOptions (bold ? semi : medium).withPointHeight (size).withKerningFactor (spacing));
}

Stage::Stage (Scene& s, bool f) : scene (s), full (f)
{
    letters = juce::Drawable::parseSVGPath (Reliant::outline); letters.setUsingNonZeroWinding (false);
    juce::PathStrokeType (16).createStrokedPath (edges, letters);
    logoScale = (full ? 440.0f : 350.0f) / 3625; logoAt = { (full ? 40.0f : 32.0f) + 1850 * logoScale, (full ? 34.0f : 66.0f) + 296 * logoScale };
    setOpaque (true); setInterceptsMouseClicks (false, false);
}

void Stage::choose (int v, bool atOnce) { chosen = v; if (atOnce) for (int i = 0; i < 3; ++i) mix[i] = i == v ? 1.0f : 0.0f; }
void Stage::fade (float seconds) { for (int i = 0; i < 3; ++i) mix[i] = juce::jlimit (0.0f, 1.0f, mix[i] + (i == chosen ? 1 : -1) * seconds / 0.35f); }

//============================================================================== light
void Stage::blur (std::vector<float>& a, int w, int h, float sigma)       // three box blurs, close to a Gaussian
{
    const float r = std::max (0.0f, (std::sqrt (4 * sigma * sigma + 1) - 1) / 2); const int whole = (int) r; const float part = r - (float) whole, norm = 1 / (2 * r + 1);
    std::vector<float> line ((size_t) std::max (w, h) * 3);
    auto run = [&] (float* data, int count, int stride)
    {
        for (int i = 0; i < count; ++i) for (int c = 0; c < 3; ++c) line[(size_t) (i * 3 + c)] = data[i * stride + c];
        for (int c = 0; c < 3; ++c)
        {
            const auto get = [&] (int i) { return i < 0 || i >= count ? 0.0f : line[(size_t) (i * 3 + c)]; };
            float sum = 0; for (int i = -whole; i <= whole; ++i) sum += get (i);
            for (int i = 0; i < count; ++i) { data[i * stride + c] = (sum + part * (get (i - whole - 1) + get (i + whole + 1))) * norm; sum += get (i + whole + 1) - get (i - whole); }
        }
    };
    for (int pass = 0; pass < 3; ++pass) { for (int y = 0; y < h; ++y) run (a.data() + y * w * 3, w, 3); for (int x = 0; x < w; ++x) run (a.data() + x * 3, h, w * 3); }
}

void Stage::drawCoarse (std::function<void (juce::Graphics&)> paintIt)
{
    coarse.clear (coarse.getBounds());
    { juce::Graphics g (coarse); g.addTransform (juce::AffineTransform::scale (1.0f / cell).translated (1, 1)); paintIt (g); }
    const juce::Image::BitmapData d (coarse, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x) { const auto* p = reinterpret_cast<const juce::PixelARGB*> (d.getPixelPointer (x, y)); auto* o = &layer[(size_t) (y * gw + x) * 3]; o[0] = p->getRed(); o[1] = p->getGreen(); o[2] = p->getBlue(); }
}

void Stage::addGlow (float amount, float width) { blur (layer, gw, gh, width / cell); for (size_t i = 0; i < glow.size(); ++i) glow[i] += layer[i] * amount; }

void Stage::light()
{
    const float w = (float) getWidth(), h = (float) getHeight(), hit = scene.hit;
    const int nw = (int) std::ceil (w / cell) + 2, nh = (int) std::ceil (h / cell) + 2;
    if (nw != gw || nh != gh)
    {
        gw = nw; gh = nh; const auto size = (size_t) (gw * gh) * 3;
        glow.assign (size, 0); layer.assign (size, 0); grain.resize (size); dustLight.assign (size, 0);
        juce::Random r (7); for (auto& v : grain) v = r.nextFloat();
        coarse = juce::Image (juce::Image::ARGB, gw, gh, true, juce::SoftwareImageType());
        backdrop = juce::Image (juce::Image::RGB, gw, gh, true, juce::SoftwareImageType());
        drawCoarse ([this] (juce::Graphics& g) { g.addTransform (juce::AffineTransform::scale (logoScale).translated (logoAt)); g.setColour (juce::Colours::white); g.fillPath (letters); g.fillPath (edges); });
        halo = layer; blur (halo, gw, gh, 22.0f / cell);
    }
    // A little light in the middle, more of it on a kick.
    const float cx = w / 2 / cell + 1, cy = 300.0f / cell + 1, reach = 640.0f / cell;
    for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x)
    {
        const float t = std::max (0.0f, 1 - std::sqrt (((float) x - cx) * ((float) x - cx) + ((float) y - cy) * ((float) y - cy)) / reach); auto* o = &glow[(size_t) (y * gw + x) * 3];
        o[0] = 2 * t; o[1] = blend (17, 28, hit) * t; o[2] = blend (21, 34, hit) * t;
    }
    const float amount = blend (0.12f, 1.0f, hit) * blend (0.56f, 0.93f, hit); for (size_t i = 0; i < glow.size(); i += 3) { glow[i + 1] += halo[i] / 255 * 141 * amount; glow[i + 2] += halo[i] / 255 * 163 * amount; }
    if (mix[0] > 0) { drawCoarse ([this] (juce::Graphics& g) { spectrum (g, 1); }); addGlow (0.6f * ease (mix[0]), 13); }
    if (mix[2] > 0) { drawCoarse ([this] (juce::Graphics& g) { wave (g, 1); }); addGlow (ease (mix[2]), 12); }
    if (mix[1] > 0) { layer = dustLight; addGlow (1.3f * ease (mix[1]), 9); }

    // The same fine grain every time hides the steps between such dark shades.
    juce::Image::BitmapData d (backdrop, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x)
    {
        const auto i = (size_t) (y * gw + x) * 3; juce::uint8 v[3]; for (size_t c = 0; c < 3; ++c) v[c] = (juce::uint8) std::min (255.0f, glow[i + c] + grain[i + c]);
        reinterpret_cast<juce::PixelRGB*> (d.getPixelPointer (x, y))->setARGB (255, v[0], v[1], v[2]);
    }
}

//============================================================================== views
void Stage::logo (juce::Graphics& g)
{
    juce::Graphics::ScopedSaveState saved (g);
    const float hit = scene.hit; g.addTransform (juce::AffineTransform::scale (logoScale).translated (logoAt));
    g.setColour (colour (0, blend (18, 58, hit), blend (22, 68, hit)));
    for (int i = 5; i > 0; --i) { const auto shift = juce::AffineTransform::translation (-7.0f * (float) i, 6.2f * (float) i); g.fillPath (letters, shift); g.fillPath (edges, shift); }
    const float f = blend (0.56f, 0.93f, hit);
    g.setColour (colour (0, 141 * f, 163 * f)); g.fillPath (letters);
    g.setColour (colour (72 * hit * hit, blend (104, 178, hit), blend (120, 192, hit))); g.fillPath (edges);
}

juce::Path Stage::barShapes() const
{
    const float floor = full ? 640.0f : 498.0f, tall = full ? 400.0f : 330.0f, wide = ((float) getWidth() - 140) / Scene::bars, w = wide * 0.56f;
    juce::Path p;
    for (int i = 0; i < Scene::bars; ++i)
    {
        const float v = std::pow (scene.bar[i], 1.75f) * tall * 1.12f + 3, r = std::min (w / 2, v);
        p.addRoundedRectangle (70 + (float) i * wide + (wide - w) / 2, floor - v, w, v, r, r, true, true, false, false);
    }
    return p;
}

void Stage::spectrum (juce::Graphics& g, float seen)
{
    const float floor = full ? 640.0f : 498.0f, tall = full ? 400.0f : 330.0f;
    juce::ColourGradient c (juce::Colour (0xff006a7d).withAlpha (seen), 0, floor, juce::Colour (0xfff4ffff).withAlpha (seen), 0, floor - tall, false);
    c.addColour (0.42, juce::Colour (0xff00cdeb).withAlpha (seen)); c.addColour (0.75, juce::Colour (0xff4cf7ff).withAlpha (seen));
    const auto shapes = barShapes(); g.setGradientFill (c); g.fillPath (shapes);

    // Their reflection on the floor, gone after 46.
    juce::Graphics::ScopedSaveState saved (g); g.reduceClipRegion (0, (int) floor + 3, getWidth(), 46);
    g.setGradientFill ({ juce::Colour (0xff00606f).withAlpha (0.2f * seen), 0, floor + 3, juce::Colour (0x0000606f), 0, floor + 49, false });
    g.fillPath (shapes, juce::AffineTransform::verticalFlip (2 * floor + 3));
}

void Stage::wave (juce::Graphics& g, float seen)
{
    const float w = (float) getWidth(), cy = full ? 360.0f : 302.0f, tall = full ? 270.0f : 205.0f, span = w - 80;
    const auto shade = [&] (float a) { juce::ColourGradient c (juce::Colour (0x0000788c), 40, 0, juce::Colour (0x0000788c), w - 40, 0, false); c.addColour (0.2, juce::Colour (0xff00c4e0).withAlpha (a)); c.addColour (0.5, juce::Colour (0xffa8fbff).withAlpha (a)); c.addColour (0.8, juce::Colour (0xff00c4e0).withAlpha (a)); return c; };
    static const auto rope = [] { std::array<float, Scene::wavePoints> e; for (size_t i = 0; i < e.size(); ++i) e[i] = std::pow (std::sin (juce::MathConstants<float>::pi * (float) i / (float) (e.size() - 1)), 1.3f); return e; }();
    const auto draw = [&] (int ago, float a, float thick, float scale)
    {
        const auto& v = scene.lineAgo (ago); juce::Path p; juce::Point<float> last;
        for (int i = 0; i < Scene::wavePoints; ++i)
        {
            const float end = std::max (0.0f, rope[(size_t) i]); const juce::Point<float> at (40 + span * (float) i / (Scene::wavePoints - 1), cy - std::tanh (v[(size_t) i] * 2.3f) * tall * scale * end);
            if (i == 0) p.startNewSubPath (at); else p.quadraticTo (last, (last + at) * 0.5f);
            last = at;
        }
        g.setGradientFill (shade (a * seen)); g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    for (int i = Scene::trails; i > 0; --i) draw (i * 2, 0.5f * std::pow (1 - (float) i / 10, 1.2f), 1.1f, 1 + (float) i * 0.05f);
    draw (0, 1, 3, 1);
}

// Each grain is one moment of the sound: up and down is what both sides share, left and right what they don't.
// Lows are deep teal, mids bright teal, highs nearly white. Grains spread a little and fade within 0.7 seconds.
void Stage::cloud (juce::Graphics& g, float seen, float pixels)
{
    const float r = full ? 310.0f : 228.0f, cx = (float) getWidth() / 2, cy = full ? 360.0f : 302.0f, margin = 16;
    const float k = juce::jlimit (0.5f, 1.5f, std::min (pixels, 1500 / (4 * r + 2 * margin)));
    const int w = (int) ((4 * r + 2 * margin) * k), h = (int) ((2 * r + 2 * margin) * k);
    if (dustPicture.getWidth() != w || dustPicture.getHeight() != h) dustPicture = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());

    // How bright a grain is from its middle (0) to its rim (1), by the square of the distance.
    static const auto profile = [] { std::array<float, 65> p; for (size_t i = 0; i < p.size(); ++i) { const float d = std::sqrt ((float) i / 64); p[i] = d < 0.35f ? blend (1, 0.55f, d / 0.35f) : 0.55f * (1 - (d - 0.35f) / 0.65f); } return p; }();
    static const float tint[3][3] { { 0, 150, 175 }, { 45, 215, 235 }, { 235, 255, 255 } }, gain[] { 1.25f, 3.3f, 5.2f }, size[] { 6.4f, 3.9f, 2.9f };

    std::fill (dustLight.begin(), dustLight.end(), 0.0f);
    juce::Image::BitmapData d (dustPicture, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < h; ++y) std::memset (d.getLinePointer (y), 0, (size_t) w * 4);
    const auto bend = [] (float v) { const float a = std::abs (v); return a < 1e-7f ? 0.0f : std::copysign (std::pow (a, 0.72f), v); };
    for (int i = Scene::dustCount - 1; i >= 0; --i)         // i: how many ago
    {
        const auto& s = scene.dust[(size_t) ((scene.dustAt - 1 - i + 2 * Scene::dustCount) % Scene::dustCount)];
        const float age = (float) i / Scene::dustCount, fade = std::pow (1 - age, 1.6f);
        std::uint32_t n = (scene.dustNumber - (std::uint32_t) i) * 2654435761u; const float jx = (float) (n & 0xffff) / 32768 - 1, jy = (float) (n >> 16) / 32768 - 1;
        for (int b = 0; b < 3; ++b)
        {
            if (b == 0 && (n & 0x100) != 0) continue;
            if (std::abs (s.mid[b]) + std::abs (s.side[b]) < 2e-5f) continue;       // silence is no dust
            float x = bend (s.side[b] * gain[b]) * 2.5f, y = -bend (s.mid[b] * gain[b]);
            const float l = std::abs (x) / 2 + std::abs (y); if (l > 0) { const float t = std::tanh (l) / l; x *= t; y *= t; }
            // A sound on the left leans left.
            const float px = -x * r + jx * 3 * (1 + age * 4), py = y * r + jy * 3 * (1 + age * 4), a = fade * (b == 0 ? 0.4f : 0.72f), rad = size[b] * (1 + age * 0.8f) / 2;
            { const int lx = (int) ((cx + px) / cell + 1), ly = (int) ((cy + py) / cell + 1); if (lx >= 0 && ly >= 0 && lx < gw && ly < gh) { auto* o = &dustLight[(size_t) (ly * gw + lx) * 3]; const float e = a * rad * rad * 1.15f / (cell * cell); for (int c = 0; c < 3; ++c) o[c] += tint[b][c] * e; } }
            const float X = (2 * r + margin + px) * k, Y = (r + margin + py) * k, R = std::max (0.8f, rad * k), inv = 64 / (R * R);
            const int x0 = std::max (0, (int) std::ceil (X - R - 0.5f)), x1 = std::min (w - 1, (int) std::floor (X + R - 0.5f)), y0 = std::max (0, (int) std::ceil (Y - R - 0.5f)), y1 = std::min (h - 1, (int) std::floor (Y + R - 0.5f));
            for (int yy = y0; yy <= y1; ++yy)
            {
                auto* row = reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (0, yy)); const float dy = (float) yy + 0.5f - Y;
                for (int xx = x0; xx <= x1; ++xx)
                {
                    const float dx = (float) xx + 0.5f - X; const int q = (int) ((dx * dx + dy * dy) * inv); if (q > 64) continue;
                    const float e = a * profile[(size_t) q]; auto& p = row[xx];
                    const int red = std::min (255, p.getRed() + (int) (tint[b][0] * e + 0.5f)), green = std::min (255, p.getGreen() + (int) (tint[b][1] * e + 0.5f)), blue = std::min (255, p.getBlue() + (int) (tint[b][2] * e + 0.5f));
                    p.setARGB ((juce::uint8) std::max ({ red, green, blue }), (juce::uint8) red, (juce::uint8) green, (juce::uint8) blue);
                }
            }
        }
    }
    juce::ignoreUnused (g, seen);
}

void Stage::paint (juce::Graphics& g)
{
    const auto begun = juce::Time::getMillisecondCounterHiRes();
    const float w = (float) getWidth(), h = (float) getHeight(), pixels = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (gw == 0) light();
    if (mix[1] > 0) cloud (g, 1, pixels);
    light();
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    g.drawImageTransformed (backdrop, juce::AffineTransform::translation (-1, -1).scaled ((float) cell));

    if (mix[0] > 0)
    {
        const float seen = ease (mix[0]); spectrum (g, seen);
        if (! full)
        {
            g.setFont (Look::font (11.5f)); g.setColour (Look::faint.withMultipliedAlpha (seen));
            for (auto [hz, name] : { std::pair (50, "50"), { 100, "100" }, { 200, "200" }, { 500, "500" }, { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" } })
                g.drawText (name, juce::Rectangle<float> (50, 16).withCentre ({ 70 + (w - 140) * std::log ((float) hz / Scene::lowest) / std::log (Scene::highest / Scene::lowest), 536 }), juce::Justification::centred, false);
        }
    }
    if (mix[1] > 0)
    {
        const float seen = ease (mix[1]), r = full ? 310.0f : 228.0f, cx = w / 2, cy = full ? 360.0f : 302.0f;
        if (! full)
        {
            juce::Path frame; frame.addQuadrilateral (cx, cy - r, cx + 2 * r, cy, cx, cy + r, cx - 2 * r, cy);
            g.setColour (juce::Colour (0xff6ec8d4).withAlpha (0.16f * seen)); g.strokePath (frame, juce::PathStrokeType (1));
            g.setFont (Look::font (12, true)); g.setColour (Look::faint.withMultipliedAlpha (seen));
            g.drawText ("LEFT", juce::Rectangle<float> (60, 16).withCentre ({ cx - 2 * r - 28, cy }), juce::Justification::centred, false);
            g.drawText ("RIGHT", juce::Rectangle<float> (60, 16).withCentre ({ cx + 2 * r + 32, cy }), juce::Justification::centred, false);
        }
        g.setOpacity (seen); g.drawImage (dustPicture, juce::Rectangle<float> (4 * r + 32, 2 * r + 32).withCentre ({ cx, cy })); g.setOpacity (1);
    }
    if (mix[2] > 0) wave (g, ease (mix[2]));
    logo (g);
    juce::ignoreUnused (h);
    lastPaint = (float) (juce::Time::getMillisecondCounterHiRes() - begun);
}
