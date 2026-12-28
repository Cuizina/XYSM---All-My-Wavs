#include "Stage.h"
#include "ReliantLogo.h"
#include <BinaryData.h>

namespace
{
float blend (float a, float b, float t) { return a + (b - a) * t; }
float ease (float t) { t = juce::jlimit (0.0f, 1.0f, t); return t * t * (3 - 2 * t); }
float part (float v) { return juce::jlimit (0.0f, 1.0f, v); }

struct Stop { float at, rgb[3]; };
using Ramp = std::array<std::array<float, 3>, 257>;
template <size_t n> Ramp makeRamp (const Stop (&stops)[n])
{
    Ramp r {}; for (size_t i = 0; i < r.size(); ++i) { const float t = (float) i / 256; size_t k = 1; while (k + 1 < n && t > stops[k].at) ++k; const float u = part ((t - stops[k - 1].at) / (stops[k].at - stops[k - 1].at)); for (size_t c = 0; c < 3; ++c) r[i][c] = blend (stops[k - 1].rgb[c], stops[k].rgb[c], u); }
    return r;
}
// From the floor up.
const Ramp& barColours() { static const Ramp r = makeRamp ({ Stop { 0, { 0, 106, 125 } }, { 0.42f, { 0, 205, 235 } }, { 0.75f, { 76, 247, 255 } }, { 1, { 244, 255, 255 } } }); return r; }
// From left to right; it also fades out over the first and the last fifth.
const Ramp& waveColours() { static const Ramp r = makeRamp ({ Stop { 0, { 0, 120, 140 } }, { 0.2f, { 0, 196, 224 } }, { 0.5f, { 168, 251, 255 } }, { 0.8f, { 0, 196, 224 } }, { 1, { 0, 120, 140 } } }); return r; }
}

juce::Font Look::font (float size, bool bold, float spacing)
{
    static const auto medium = juce::Typeface::createSystemTypefaceFor (BinaryData::InterDisplayMedium_otf, BinaryData::InterDisplayMedium_otfSize);
    static const auto semi = juce::Typeface::createSystemTypefaceFor (BinaryData::InterDisplaySemiBold_otf, BinaryData::InterDisplaySemiBold_otfSize);
    return juce::Font (juce::FontOptions (bold ? semi : medium).withPointHeight (size).withKerningFactor (spacing));
}

Stage::Stage (Scene& s, bool f) : scene (s), full (f), floor (f ? 640.0f : 498.0f), tall (f ? 400.0f : 330.0f), middle (f ? 360.0f : 302.0f), reach (f ? 310.0f : 228.0f), swing (f ? 270.0f : 205.0f)
{
    logoScale = (full ? 440.0f : 350.0f) / 3625; logoAt = { (full ? 40.0f : 32.0f) + 1850 * logoScale, (full ? 34.0f : 66.0f) + 296 * logoScale };
    juce::Random r (7); noise.resize (4096 + 64 * 97); for (auto& v : noise) v = r.nextFloat();
    setOpaque (true); setInterceptsMouseClicks (false, false);
}

void Stage::choose (int v, bool atOnce) { chosen = v; if (atOnce) for (int i = 0; i < 3; ++i) mix[i] = i == v ? 1.0f : 0.0f; }
void Stage::fade (float seconds) { for (int i = 0; i < 3; ++i) mix[i] = juce::jlimit (0.0f, 1.0f, mix[i] + (i == chosen ? 1 : -1) * seconds / 0.35f); }

//============================================================================== what stays the same until the window changes size
void Stage::layOut (float pixels)
{
    const float w = (float) getWidth(), h = (float) getHeight(), k = std::min (pixels, (float) std::sqrt (mostPixels / (w * h)));
    const int nw = juce::roundToInt (w * k), nh = juce::roundToInt (h * k);
    if (nw == width && nh == height) return;
    width = nw; height = nh; scale = k; picture = juce::Image (juce::Image::ARGB, width, height, false);

    gw = (int) std::ceil (w / cell) + 2; gh = (int) std::ceil (h / cell) + 2; const auto size = (size_t) (gw * gh) * 3;
    glow.assign (size, 0); layer.assign (size, 0); wideGlow.assign ((size_t) (width * gh) * 3, 0); distance.resize ((size_t) (gw * gh));
    const float cx = w / 2 / cell + 0.5f, cy = 300.0f / cell + 0.5f;
    for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x) distance[(size_t) (y * gw + x)] = std::max (0.0f, 1 - std::hypot ((float) x - cx, (float) y - cy) / (640.0f / cell));
    columnFrom.resize ((size_t) width); columnPart.resize ((size_t) width);
    for (int x = 0; x < width; ++x) { const float at = ((float) x + 0.5f) / scale / cell + 0.5f; const int i = juce::jlimit (0, gw - 2, (int) at); columnFrom[(size_t) x] = i; columnPart[(size_t) x] = at - (float) i; }

    // The logo as three masks: its side, its face and its edge.
    auto letters = juce::Drawable::parseSVGPath (Reliant::outline); letters.setUsingNonZeroWinding (false); juce::Path edges; juce::PathStrokeType (16).createStrokedPath (edges, letters);
    const auto place = juce::AffineTransform::scale (logoScale).translated (logoAt).scaled (scale);
    masks.area = edges.getBounds().expanded (45).transformedBy (place).getSmallestIntegerContainer().expanded (1).getIntersection ({ 0, 0, width, height });
    const auto draw = [&] (std::vector<float>& mask, int iw, int ih, const juce::AffineTransform& t, bool side, bool face, bool edge)
    {
        juce::Image im (juce::Image::ARGB, iw, ih, true, juce::SoftwareImageType()); { juce::Graphics g (im); g.setColour (juce::Colours::white);
        const auto put = [&] (const juce::AffineTransform& a) { if (face || side) g.fillPath (letters, a); if (edge || side) g.fillPath (edges, a); };
        if (side) for (int i = 5; i > 0; --i) put (juce::AffineTransform::translation (-7.0f * (float) i, 6.2f * (float) i).followedBy (t)); else put (t); }
        const juce::Image::BitmapData d (im, juce::Image::BitmapData::readOnly); mask.resize ((size_t) (iw * ih)); for (int y = 0; y < ih; ++y) for (int x = 0; x < iw; ++x) mask[(size_t) (y * iw + x)] = d.getPixelColour (x, y).getFloatAlpha();
    };
    const auto local = place.translated ((float) -masks.area.getX(), (float) -masks.area.getY());
    draw (masks.side, masks.area.getWidth(), masks.area.getHeight(), local, true, false, false); draw (masks.face, masks.area.getWidth(), masks.area.getHeight(), local, false, true, false); draw (masks.edge, masks.area.getWidth(), masks.area.getHeight(), local, false, false, true);
    std::vector<float> shape; draw (shape, gw, gh, juce::AffineTransform::scale (logoScale).translated (logoAt).scaled (1.0f / cell).translated (1, 1), false, true, true);
    halo.assign (size, 0); for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x) halo[(size_t) ((y * 3 + 1) * gw + x)] = shape[(size_t) (y * gw + x)];
    blur (halo, gw, gh, 22.0f / cell);
}

//============================================================================== light
void Stage::blur (std::vector<float>& a, int w, int h, float sigma)       // three box blurs, close to a Gaussian
{
    const float r = std::max (0.0f, (std::sqrt (4 * sigma * sigma + 1) - 1) / 2); const int whole = (int) r, pad = whole + 1; const float rest = r - (float) whole, norm = 1 / (2 * r + 1);
    std::vector<float> line ((size_t) (w + 2 * pad)), sum ((size_t) w), copy ((size_t) (w * (h + 2 * pad)));
    for (int c = 0; c < 3; ++c)
    {
        const auto row = [&] (int y) { return a.data() + (size_t) ((y * 3 + c) * w); };
        for (int pass = 0; pass < 3; ++pass)
        {
            for (int y = 0; y < h; ++y)
            {
                auto* d = row (y); std::fill (line.begin(), line.end(), 0.0f); std::copy (d, d + w, line.begin() + pad); const float* p = line.data() + pad;
                float s = 0; for (int i = -whole; i <= whole; ++i) s += p[i];
                for (int x = 0; x < w; ++x) { d[x] = (s + rest * (p[x - pad] + p[x + pad])) * norm; s += p[x + pad] - p[x - whole]; }
            }
            // Whole rows at a time, going down.
            std::fill (copy.begin(), copy.end(), 0.0f); for (int y = 0; y < h; ++y) std::copy (row (y), row (y) + w, copy.begin() + (y + pad) * w);
            const auto from = [&] (int y) { return copy.data() + (size_t) ((y + pad) * w); };
            std::fill (sum.begin(), sum.end(), 0.0f); for (int i = -whole; i <= whole; ++i) { const auto* p = from (i); for (int x = 0; x < w; ++x) sum[(size_t) x] += p[x]; }
            for (int y = 0; y < h; ++y)
            {
                auto* d = row (y); const auto *up = from (y - pad), *down = from (y + pad), *gone = from (y - whole);
                for (int x = 0; x < w; ++x) { d[x] = (sum[(size_t) x] + rest * (up[x] + down[x])) * norm; sum[(size_t) x] += down[x] - gone[x]; }
            }
        }
    }
}

void Stage::addGlow (float amount, float size)
{
    blur (layer, gw, gh, size / cell); for (size_t i = 0; i < glow.size(); ++i) glow[i] += layer[i] * amount;
    std::fill (layer.begin(), layer.end(), 0.0f);
}

void Stage::light()
{
    const float hit = scene.hit, amount = blend (0.12f, 1.0f, hit) * blend (0.56f, 0.93f, hit), middleLight[] { 2, blend (17, 28, hit), blend (21, 34, hit) }, logoLight[] { 0, 141 * amount, 163 * amount };
    for (int y = 0; y < gh; ++y) for (int c = 0; c < 3; ++c)       // a little light in the middle, more of it on a kick
    {
        auto* o = &glow[(size_t) ((y * 3 + c) * gw)]; const auto *d = &distance[(size_t) (y * gw)], *l = &halo[(size_t) ((y * 3 + 1) * gw)];
        for (int x = 0; x < gw; ++x) o[x] = d[x] * middleLight[c] + l[x] * logoLight[c];
    }
    const Sheet coarse { layer.data(), gw, 0, gh, 1.0f / cell, 1 };
    if (mix[0] > 0) { bars (coarse, 1); addGlow (0.6f * ease (mix[0]), 13); }
    if (mix[2] > 0) { strands (rough, gw, coarse.scale, coarse.move); wave (coarse, rough, 1); addGlow (ease (mix[2]), 12); }
    if (mix[1] > 0)
    {
        static const float tint[3][3] { { 0, 150, 175 }, { 45, 215, 235 }, { 235, 255, 255 } };
        for (const auto& s : grains) { const int x = (int) (s.x / cell + 1), y = (int) (s.y / cell + 1); if (x < 0 || y < 0 || x >= gw || y >= gh) continue; const float e = s.light * s.radius * s.radius * 1.15f / (cell * cell); for (int c = 0; c < 3; ++c) coarse.row (y, c)[x] += tint[s.band][c] * e; }
        addGlow (1.3f * ease (mix[1]), 9);
    }
    // Spread to the full width here, down to the full height row by row later.
    for (int r = 0; r < gh * 3; ++r) { const auto* from = &glow[(size_t) (r * gw)]; auto* to = &wideGlow[(size_t) r * (size_t) width]; for (int x = 0; x < width; ++x) { const auto i = (size_t) columnFrom[(size_t) x]; to[x] = from[i] + (from[i + 1] - from[i]) * columnPart[(size_t) x]; } }
}

//============================================================================== views
void Stage::bars (const Sheet& s, float seen) const
{
    const float wide = ((float) getWidth() - 140) / Scene::bars, w = wide * 0.56f * s.scale, bottom = floor * s.scale + s.move; const auto& colours = barColours();
    for (int i = 0; i < Scene::bars; ++i)
    {
        const float v = (std::pow (scene.bar[i], 1.75f) * tall * 1.12f + 3) * s.scale, r = std::min (w / 2, v), top = bottom - v, cx = (70 + ((float) i + 0.5f) * wide) * s.scale + s.move;
        for (int y = std::max (s.y0, (int) top); y < std::min (s.y1, (int) std::ceil (bottom)); ++y)
        {
            const float mid = (float) y + 0.5f, dy = std::max (0.0f, top + r - std::max (mid, top)), half = w / 2 - (r - std::sqrt (std::max (0.0f, r * r - dy * dy)));
            const float inside = part (mid + 0.5f - top) * part (bottom - mid + 0.5f) * seen, from = cx - half, to = cx + half;
            const auto& colour = colours[(size_t) (part ((bottom - mid) / (tall * s.scale)) * 256)];
            float* o[] { s.row (y, 0), s.row (y, 1), s.row (y, 2) };
            for (int x = std::max (0, (int) from); x < std::min (s.w, (int) std::ceil (to)); ++x) { const float a = inside * part (std::min ((float) x + 1, to) - std::max ((float) x, from)); for (size_t c = 0; c < 3; ++c) o[c][x] += (colour[c] - o[c][x]) * a; }
        }
    }
}

void Stage::reflection (const Sheet& s, float seen) const       // on the floor, gone after 46
{
    const float wide = ((float) getWidth() - 140) / Scene::bars, w = wide * 0.56f * s.scale, start = floor + 3;
    for (int y = std::max (s.y0, (int) std::ceil (start * s.scale)); y < std::min (s.y1, (int) ((start + 46) * s.scale)); ++y)
    {
        const float down = ((float) y + 0.5f) / s.scale - start, a = 0.2f * seen * (1 - down / 46); float *g = s.row (y, 1), *b = s.row (y, 2), *r = s.row (y, 0);
        for (int i = 0; i < Scene::bars; ++i)
        {
            const float v = std::pow (scene.bar[i], 1.75f) * tall * 1.12f + 3, inside = a * part ((v - down) * s.scale + 0.5f); if (inside <= 0) continue;
            const float from = (70 + ((float) i + 0.5f) * wide) * s.scale - w / 2, to = from + w;
            for (int x = (int) from; x < std::min (s.w, (int) std::ceil (to)); ++x) { const float e = inside * part (std::min ((float) x + 1, to) - std::max ((float) x, from)); r[x] -= r[x] * e; g[x] += (96 - g[x]) * e; b[x] += (111 - b[x]) * e; }
        }
    }
}

// Every line has one height per column, so it is drawn column by column. Between the points it follows a smooth curve.
void Stage::strands (std::vector<Strand>& all, int w, float k, float move) const
{
    static const auto rope = [] { std::array<float, Scene::wavePoints> e; for (size_t i = 0; i < e.size(); ++i) e[i] = std::pow (std::max (0.0f, std::sin (juce::MathConstants<float>::pi * (float) i / (float) (e.size() - 1))), 1.3f); return e; }();
    all.resize (Scene::trails + 1); const float span = (float) getWidth() - 80;
    for (int n = 0; n <= Scene::trails; ++n)
    {
        auto& s = all[(size_t) n]; const int ago = Scene::trails - n; const auto& v = scene.lineAgo (ago * 2); std::array<float, Scene::wavePoints> p;
        for (size_t i = 0; i < p.size(); ++i) p[i] = (middle - std::tanh (v[i] * 2.3f) * swing * (1 + (float) ago * 0.05f) * rope[i]) * k + move;
        s.half = (ago ? 1.1f : 3.0f) * k / 2; s.strength = ago ? 0.5f * std::pow (1 - (float) ago / 10, 1.2f) : 1.0f;
        if (s.half < 0.5f) s.strength *= 2 * s.half / ((s.half + 0.5f) * (s.half + 0.5f));      // thinner than a pixel is fainter
        s.y.assign ((size_t) w, -1.0e6f); s.lean.assign ((size_t) w, 1); const float step = (float) (Scene::wavePoints - 1) / (span * k);
        for (int x = 0; x < w; ++x)
        {
            const float at = ((float) x + 0.5f - move - 40 * k) * step; if (at < 0 || at > Scene::wavePoints - 1) continue;
            const int i = juce::jlimit (1, Scene::wavePoints - 2, (int) (at + 0.5f)); const float t = juce::jlimit (0.0f, 1.0f, at + 0.5f - (float) i), a = p[(size_t) i - 1], b = p[(size_t) i], c = p[(size_t) i + 1];
            s.y[(size_t) x] = 0.5f * ((a + b) + t * (2 * (b - a) + t * (a - 2 * b + c))); const float slope = ((b - a) + t * (a - 2 * b + c)) * step;
            s.lean[(size_t) x] = 1 / std::sqrt (1 + slope * slope);
        }
    }
}

void Stage::wave (const Sheet& s, const std::vector<Strand>& all, float seen) const
{
    const auto& colours = waveColours(); const float span = ((float) getWidth() - 80) * s.scale;
    for (const auto& line : all) for (int x = 0; x < s.w; ++x)
    {
        const float y = line.y[(size_t) x], lean = line.lean[(size_t) x], far = (line.half + 0.5f) / lean;
        const int from = std::max (s.y0, (int) std::floor (y - far)), to = std::min (s.y1 - 1, (int) std::ceil (y + far)); if (from > to) continue;
        const float along = part (((float) x + 0.5f - s.move - 40 * s.scale) / span), a = line.strength * seen * part (std::min (along, 1 - along) / 0.2f); const auto& colour = colours[(size_t) (along * 256)];
        for (int yy = from; yy <= to; ++yy) { const float e = a * part (line.half + 0.5f - std::abs ((float) yy + 0.5f - y) * lean); if (e > 0) for (int c = 0; c < 3; ++c) { auto& o = s.row (yy, c)[x]; o += (colour[(size_t) c] - o) * e; } }
    }
}

// Each grain is one moment of the sound: up and down is what both sides share, left and right what they don't.
// Lows are deep teal, mids bright teal, highs nearly white. Grains spread a little and fade within 0.7 seconds.
void Stage::placeDust()
{
    static const float gain[] { 1.25f, 3.3f, 5.2f }, size[] { 6.4f, 3.9f, 2.9f }; const float cx = (float) getWidth() / 2;
    const auto bend = [] (float v) { const float a = std::abs (v); return a < 1e-7f ? 0.0f : std::copysign (std::pow (a, 0.72f), v); };
    grains.clear();
    for (int i = Scene::dustCount - 1; i >= 0; --i)         // i: how many ago
    {
        const auto& s = scene.dust[(size_t) ((scene.dustAt - 1 - i + 2 * Scene::dustCount) % Scene::dustCount)];
        const float age = (float) i / Scene::dustCount, fades = std::pow (1 - age, 1.6f);
        const std::uint32_t n = (scene.dustNumber - (std::uint32_t) i) * 2654435761u; const float jx = (float) (n & 0xffff) / 32768 - 1, jy = (float) (n >> 16) / 32768 - 1;
        for (int b = (n & 0x100) != 0 ? 1 : 0; b < 3; ++b)
        {
            if (std::abs (s.mid[b]) + std::abs (s.side[b]) < 2e-5f) continue;       // silence is no dust
            float x = bend (s.side[b] * gain[b]) * 2.5f, y = -bend (s.mid[b] * gain[b]); const float l = std::abs (x) / 2 + std::abs (y); if (l > 0) { const float t = std::tanh (l) / l; x *= t; y *= t; }
            // A sound on the left leans left.
            grains.push_back ({ cx - x * reach + jx * 3 * (1 + age * 4), middle + y * reach + jy * 3 * (1 + age * 4), size[b] * (1 + age * 0.8f) / 2, fades * (b == 0 ? 0.4f : 0.72f), b });
        }
    }
}

void Stage::dust (const Sheet& s, float seen) const
{
    // How bright a grain is from its middle (0) to its rim (1), by the square of the distance.
    static const auto profile = [] { std::array<float, 66> p {}; for (size_t i = 0; i < 65; ++i) { const float d = std::sqrt ((float) i / 64); p[i] = d < 0.35f ? blend (1, 0.55f, d / 0.35f) : 0.55f * (1 - (d - 0.35f) / 0.65f); } return p; }();
    static const float tint[3][3] { { 0, 150, 175 }, { 45, 215, 235 }, { 235, 255, 255 } };
    for (const auto& d : grains)
    {
        const float X = d.x * s.scale + s.move, Y = d.y * s.scale + s.move, R = std::max (0.8f, d.radius * s.scale), inv = 64 / (R * R);
        const int y0 = std::max (s.y0, (int) std::ceil (Y - R - 0.5f)), y1 = std::min (s.y1 - 1, (int) std::floor (Y + R - 0.5f)); if (y0 > y1) continue;
        const int x0 = std::max (0, (int) std::ceil (X - R - 0.5f)), x1 = std::min (s.w - 1, (int) std::floor (X + R - 0.5f)); const float a = d.light * seen;
        for (int y = y0; y <= y1; ++y)
        {
            const float dy = (float) y + 0.5f - Y; float *r = s.row (y, 0), *g = s.row (y, 1), *b = s.row (y, 2);
            for (int x = x0; x <= x1; ++x) { const float dx = (float) x + 0.5f - X, e = a * profile[(size_t) std::min (65, (int) ((dx * dx + dy * dy) * inv))]; r[x] += tint[d.band][0] * e; g[x] += tint[d.band][1] * e; b[x] += tint[d.band][2] * e; }
        }
    }
}

void Stage::logo (const Sheet& s) const
{
    const float hit = scene.hit, f = blend (0.56f, 0.93f, hit), side[] { 0, blend (18, 58, hit), blend (22, 68, hit) }, face[] { 0, 141 * f, 163 * f }, edge[] { 72 * hit * hit, blend (104, 178, hit), blend (120, 192, hit) };
    const auto& a = masks.area; const int w = a.getWidth();
    for (int y = std::max (s.y0, a.getY()); y < std::min (s.y1, a.getBottom()); ++y)
    {
        const auto at = (size_t) ((y - a.getY()) * w); const float *ms = &masks.side[at], *mf = &masks.face[at], *me = &masks.edge[at];
        for (int c = 0; c < 3; ++c) { auto* o = s.row (y, c) + a.getX(); for (int x = 0; x < w; ++x) { float v = o[x]; v += (side[c] - v) * ms[x]; v += (face[c] - v) * mf[x]; v += (edge[c] - v) * me[x]; o[x] = v; } }
    }
}

void Stage::rows (int y0, int y1, juce::Image::BitmapData& out) const
{
    std::vector<float> data ((size_t) ((y1 - y0) * 3) * (size_t) width); const Sheet s { data.data(), width, y0, y1, scale, 0 };
    for (int y = y0; y < y1; ++y)
    {
        const float at = ((float) y + 0.5f) / scale / cell + 0.5f; const int i = juce::jlimit (0, gh - 2, (int) at); const float t = at - (float) i;
        for (int c = 0; c < 3; ++c) { auto* o = s.row (y, c); const float *a = &wideGlow[(size_t) (i * 3 + c) * (size_t) width], *b = a + (size_t) width * 3; for (int x = 0; x < width; ++x) o[x] = a[x] + (b[x] - a[x]) * t; }
    }
    if (mix[0] > 0) { bars (s, ease (mix[0])); reflection (s, ease (mix[0])); }
    if (mix[1] > 0) dust (s, ease (mix[1]));
    if (mix[2] > 0) wave (s, fine, ease (mix[2]));
    logo (s);
    for (int y = y0; y < y1; ++y)
    {
        // The same fine grain every time hides the steps between such dark shades.
        auto* o = reinterpret_cast<juce::uint32*> (out.getLinePointer (y)); const float *r = s.row (y, 0), *g = s.row (y, 1), *b = s.row (y, 2);
        for (int x = 0; x < width; x += 4096)
        {
            const float* n = &noise[(size_t) ((y * 37) % 97) * 64]; const int end = std::min (width - x, 4096);
            for (int i = 0; i < end; ++i) { const auto R = (juce::uint32) std::min (255.0f, r[x + i] + n[i]), G = (juce::uint32) std::min (255.0f, g[x + i] + n[i]), B = (juce::uint32) std::min (255.0f, b[x + i] + n[i]); o[x + i] = 0xff000000u | (R << 16) | (G << 8) | B; }
        }
    }
}

void Stage::paint (juce::Graphics& g)
{
    const auto begun = juce::Time::getMillisecondCounterHiRes();
    const float w = (float) getWidth(), pixels = g.getInternalContext().getPhysicalPixelScaleFactor();
    layOut (pixels);
    if (mix[1] > 0) placeDust();
    if (mix[2] > 0) strands (fine, width, scale, 0);
    light();
    {
        juce::Image::BitmapData out (picture, juce::Image::BitmapData::writeOnly);
        jassert (out.pixelStride == 4);
        constexpr int band = 48; const int count = (height + band - 1) / band; std::atomic<int> next { 0 }, busy { pool.getNumThreads() };
        const auto work = [&] { for (int i = next++; i < count; i = next++) rows (i * band, std::min (height, (i + 1) * band), out); };
        for (int i = pool.getNumThreads(); --i >= 0;) pool.addJob ([&] { work(); if (--busy == 0) done.signal(); });
        work(); done.wait();
    }
    lastWork = (float) (juce::Time::getMillisecondCounterHiRes() - begun);
    g.setImageResamplingQuality (scale < pixels * 0.999f ? juce::Graphics::mediumResamplingQuality : juce::Graphics::lowResamplingQuality);
    g.drawImageTransformed (picture, juce::AffineTransform::scale (w / (float) width, (float) getHeight() / (float) height));

    if (mix[0] > 0 && ! full)
    {
        g.setFont (Look::font (11.5f)); g.setColour (Look::faint.withMultipliedAlpha (ease (mix[0])));
        for (auto [hz, name] : { std::pair (50, "50"), { 100, "100" }, { 200, "200" }, { 500, "500" }, { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" } })
            g.drawText (name, juce::Rectangle<float> (50, 16).withCentre ({ 70 + (w - 140) * std::log ((float) hz / Scene::lowest) / std::log (Scene::highest / Scene::lowest), 536 }), juce::Justification::centred, false);
    }
    if (mix[1] > 0 && ! full)
    {
        const float seen = ease (mix[1]), cx = w / 2; g.setColour (juce::Colour (0xff6ec8d4).withAlpha (0.16f * seen));
        for (float x : { -2 * reach, 2 * reach }) for (float y : { -reach, reach }) g.drawLine (cx + x, middle, cx, middle + y, 1);
        g.setFont (Look::font (12, true)); g.setColour (Look::faint.withMultipliedAlpha (seen));
        g.drawText ("LEFT", juce::Rectangle<float> (60, 16).withCentre ({ cx - 2 * reach - 28, middle }), juce::Justification::centred, false);
        g.drawText ("RIGHT", juce::Rectangle<float> (60, 16).withCentre ({ cx + 2 * reach + 32, middle }), juce::Justification::centred, false);
    }
    lastPaint = (float) (juce::Time::getMillisecondCounterHiRes() - begun);
}
