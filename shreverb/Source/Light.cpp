#include "Light.h"
#include <array>

namespace
{
constexpr float baseAngle = 0.20f, slot = 8, rainbowAt = 0.8f;      // the light's direction; half the width of a dial's slot; how strong the rainbow on Sheen is, always
float part (float v) { return juce::jlimit (0.0f, 1.0f, v); }
float mix (float a, float b, float t) { return a + (b - a) * t; }
float step (float a, float b, float x) { const float t = part ((x - a) / (b - a)); return t * t * (3 - 2 * t); }
float sq (float x) { return x * x; }

struct RGB { float r = 0, g = 0, b = 0; };
RGB operator* (RGB a, RGB b) { return { a.r * b.r, a.g * b.g, a.b * b.b }; }
RGB operator* (RGB a, float s) { return { a.r * s, a.g * s, a.b * s }; }
RGB operator+ (RGB a, RGB b) { return { a.r + b.r, a.g + b.g, a.b + b.b }; }
RGB mix (RGB a, RGB b, float t) { return a * (1 - t) + b * t; }
RGB linear (float r, float g, float b) { return { std::pow (r, 2.2f), std::pow (g, 2.2f), std::pow (b, 2.2f) }; }
RGB rainbow (float x) { const auto c = [x] (float o) { return 0.5f + 0.5f * std::cos (6.283f * (x + o)); }; return { c (0), c (0.33f), c (0.62f) }; }

struct Tints { RGB surface, sun, sky; };
Tints tints (int tab)       // clay, purple and blue. The same always: Color is only heard
{
    const float color = tab == 0 ? 0.12f : tab == 1 ? 0.5f : 0.86f;
    const RGB warm = linear (0.75f, 0.35f, 0.19f), middle = linear (0.49f, 0.38f, 0.48f), cold = linear (0.18f, 0.36f, 0.55f);
    RGB surface = color < 0.5f ? mix (warm, middle, color * 2) : mix (middle, cold, color * 2 - 1);
    const float more = tab == 1 ? 1.42f : tab == 2 ? 1.22f : 1.0f, grey = 0.2126f * surface.r + 0.7152f * surface.g + 0.0722f * surface.b; surface = { grey + (surface.r - grey) * more, grey + (surface.g - grey) * more, grey + (surface.b - grey) * more };
    return { surface, mix (RGB { 1.12f, 1, 0.84f }, RGB { 0.92f, 1, 1.12f }, color), mix (RGB { 0.62f, 0.52f, 0.66f }, RGB { 0.5f, 0.62f, 0.85f }, color) };
}

float hash (int x, int y) { auto n = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u; n = (n ^ (n >> 13)) * 1274126177u; return (float) ((n ^ (n >> 16)) & 0xffffff) / 16777216.0f; }
float noise (float x, float y)
{
    const float fx = std::floor (x), fy = std::floor (y); const int i = (int) fx, j = (int) fy; float u = x - fx, v = y - fy; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
    return mix (mix (hash (i, j), hash (i + 1, j), u), mix (hash (i, j + 1), hash (i + 1, j + 1), u), v);
}
float cloud (float x, float y, int layers) { float a = 0.5f, s = 0; for (int i = 0; i < layers; ++i) { s += a * noise (x, y); x = x * 2.03f + 7; y = y * 2.03f + 7; a *= 0.5f; } return s; }
float fallOff (float x, float y) { return mix (1.18f, 0.62f, step (-100, 1650, x + y * 0.35f)); }
float vignette (float x, float y) { const float a = (x - 750) / 750 * 0.8f, b = (y - 470) / 470 * 0.8f, d = std::sqrt (a * a + b * b); return 1 - 0.16f * d * d * d; }

void blur (std::vector<float>& a, int w, int h, float sigma)        // three box blurs, close to a Gaussian
{
    const int r = juce::jmax (1, juce::roundToInt ((std::sqrt (4 * sigma * sigma + 1) - 1) / 2)); std::vector<float> line ((size_t) juce::jmax (w, h));
    const auto pass = [&] (float* p, int n, int gap)
    {
        const auto at = [&] (int i) { return p[juce::jlimit (0, n - 1, i) * gap]; };
        float s = 0; for (int i = -r; i <= r; ++i) s += at (i);
        for (int i = 0; i < n; ++i) { line[(size_t) i] = s / (float) (2 * r + 1); s += at (i + r + 1) - at (i - r); }
        for (int i = 0; i < n; ++i) p[i * gap] = line[(size_t) i];
    };
    for (int t = 0; t < 3; ++t) { for (int y = 0; y < h; ++y) pass (a.data() + y * w, w, 1); for (int x = 0; x < w; ++x) pass (a.data() + x, h, w); }
}
}

juce::Colour Plan::ink (int tab) { return juce::Colour (tab == 0 ? 0xff6b3423 : tab == 1 ? 0xff4b3a50 : 0xff1e3c58); }

Light::Light()
{
    // From light to what the screen shows: bright parts roll off gently, like film.
    film.resize (8194);
    for (size_t i = 0; i < film.size(); ++i) { float c = (float) i / 4096; c = c * (1 + c * 0.12f) / (1 + c * 0.32f) * 1.12f; film[i] = (uint16_t) juce::jlimit (0.0f, 65279.0f, std::pow (c, 1 / 2.2f) * 255 * 256); }
    dirX = std::cos (baseAngle); dirY = std::sin (baseAngle); leaves();
    cw = Plan::wide / 8 + 2; ch = Plan::high / 8 + 2; stains.resize ((size_t) (cw * ch));       // large, faint stains
    for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) stains[(size_t) (y * cw + x)] = cloud ((float) (x * 8) * 0.012f + 3, (float) (y * 8) * 0.012f + 3, 4) - 0.5f;
}

float Light::distance (const Form& f, float x, float y)
{
    if (! f.square) return std::sqrt (x * x + y * y) - f.wide;
    const float a = std::abs (x) - f.wide + 16, b = std::abs (y) - f.high + 16, c = std::max (a, 0.0f), d = std::max (b, 0.0f); return std::sqrt (c * c + d * d) + std::min (std::max (a, b), 0.0f) - 16;
}

//============================================================================== what stays the same until the window changes size
void Light::layOut (float scale)
{
    k = scale; w = juce::roundToInt (Plan::wide * k); h = juce::roundToInt (Plan::high * k);
    picture = juce::Image (juce::Image::ARGB, w, h, false);      // on a Mac an RGB one would be ARGB too, with an alpha that's easily forgotten
    for (auto* v : { &sun, &sky }) { v->clear(); v->reserve ((size_t) (w * h)); }        // filled as it's baked: so much memory at once would take a while by itself
}

void Light::layGround (float scale)         // the same for all three tabs
{
    laid = scale; const float k = scale; const int w = juce::roundToInt (Plan::wide * k);
    leafAt.resize ((size_t) w); leafPart.resize ((size_t) w); for (int px = 0; px < w; ++px) { const float gx = (((float) px + 0.5f) / k + margin) / cell; leafAt[(size_t) px] = (int) gx; leafPart[(size_t) px] = gx - (float) (int) gx; }

    // The grain is so fine that a repeating tile of it can't be seen.
    const auto tile = (size_t) (grainSize * grainSize); grain.resize (tile); relief.resize (tile); dust.resize (tile);
    for (int y = 0; y < grainSize; ++y) for (int x = 0; x < grainSize; ++x) { grain[(size_t) (y * grainSize + x)] = cloud ((float) x / k * 0.55f, (float) y / k * 0.55f, 5) - 0.5f; dust[(size_t) (y * grainSize + x)] = (juce::uint8) (hash (x + 9000, y) * 255.99f); }
    const int e = juce::jmax (1, juce::roundToInt (0.35f * k)); const float cs = std::cos (baseAngle), sn = std::sin (baseAngle), to = 0.7f / ((float) e * 2 / k);
    for (int y = 0; y < grainSize; ++y) for (int x = 0; x < grainSize; ++x)
    {
        const auto at = [&] (int i, int j) { return grain[(size_t) (((y + j) & (grainSize - 1)) * grainSize + ((x + i) & (grainSize - 1)))]; };
        relief[(size_t) (y * grainSize + x)] = -to * (cs * (at (e, 0) - at (-e, 0)) + sn * (at (0, e) - at (0, -e)));
    }
}

std::vector<Light::Knob> Light::knobsOf (int tab) const
{
    std::vector<Knob> all { { Plan::sizeX, Plan::sizeY, { Plan::sizeR, Plan::sizeR, false } } };
    for (int i = 0; i < Plan::rounds (tab); ++i) { const auto n = Plan::round (tab, i); all.push_back ({ n.x, n.y, { n.r, n.r, n.square } }); }

    return all;
}

void Light::bake (int first, int last)
{
    const int tab = open; const bool glossy = tab == 2; const float steep = glossy ? 9.0f : 2.6f; const auto all = knobsOf (tab); sun.resize ((size_t) (last * w)); sky.resize ((size_t) (last * w));
    {
        for (int py = first; py < last; ++py)
        {
            const float y = ((float) py + 0.5f) / k; const int cy = (int) (y / 8); const float ty = y / 8 - (float) cy; const auto* g = &grain[(size_t) ((py & (grainSize - 1)) * grainSize)]; const auto* s = &relief[(size_t) ((py & (grainSize - 1)) * grainSize)];
            for (int px = 0; px < w; ++px)
            {
                const float x = ((float) px + 0.5f) / k; float ao = 1;
                for (size_t q = 0; q < all.size(); ++q) if (const auto& n = all[q]; (q == 0 || Plan::riser (tab, (int) q - 1) < 0) && std::abs (y - n.y) < n.form.wide * 2.2f && std::abs (x - n.x) < n.form.wide * 2.2f) ao *= 1 - 0.42f * std::exp (-std::max (0.0f, distance (n.form, x - n.x, y - n.y)) / (n.form.wide * 0.16f));
                const int cx = (int) (x / 8); const float tx = x / 8 - (float) cx; const auto* c = &stains[(size_t) (cy * cw + cx)]; const float stain = mix (mix (c[0], c[1], tx), mix (c[cw], c[cw + 1], tx), ty);
                const float body = (1 + g[px & (grainSize - 1)] * (glossy ? 0.03f : 0.13f) + stain * 0.16f) * mix (1, ao, 0.55f) * vignette (x, y);
                float open = 1, lip = 0;        // the slots the vertical dials run in: dark on the side the light comes from, a bright edge on the other
                if (std::abs (y - Plan::sizeY) < Plan::dialHalf + 8) for (int i = 0; i < Plan::dials (tab); ++i)
                {
                    const float sx = x - Plan::dialX (tab, i), sy = std::max (0.0f, std::abs (y - Plan::sizeY) - (Plan::dialHalf - slot)), d = std::sqrt (sx * sx + sy * sy) - slot; if (d > 5) continue;
                    const float in = part (0.5f - d * k); open = 1 - in * (glossy ? 0.55f : 0.66f) * (0.55f + 0.45f * step (slot, -slot * 0.6f, sx)); lip = step (2.4f, 0, std::abs (d - 0.8f)) * step (0, 1, sx / slot) * 0.32f;
                    ao *= mix (1, 0.72f, in);
                }
                sun[(size_t) (py * w + px)] = (open + lip) * body * fallOff (x, y) * std::max (0.0f, 1 + s[px & (grainSize - 1)] / steep * 1.05f) * 1.02f;
                sky[(size_t) (py * w + px)] = body * 0.30f * ao * 0.8f;
            }
        }
    }

}

bool Light::bakeRest (int turn)
{
    const int tab = open; const auto all = knobsOf (tab); constexpr int some = 8;
    // The dark strip behind the tabs, and the bright edge of the front sheet.
    stripRows = juce::jmin (h, (int) std::ceil (100 * k)); strip.resize ((size_t) (stripRows * w * 3));
    if (turn * some < stripRows)
    {
    for (int py = turn * some; py < std::min (stripRows, (turn + 1) * some); ++py) for (int px = 0; px < w; ++px)
    {
        const float x = ((float) px + 0.5f) / k, y = ((float) py + 0.5f) / k, a = 84 - y; const auto box = [&] (float tx) { const float p = std::abs (x - tx) - Plan::tabHalf + 16, q = std::abs (y - 70) - 42 + 16; return std::hypot (std::max (p, 0.0f), std::max (q, 0.0f)) + std::min (std::max (p, q), 0.0f) - 16; };
        const float b = box (Plan::tabX (tab)), t = part (0.5f + 0.5f * (b - a) / 14), front = -(mix (b, a, t) - 14 * t * (1 - t)); float back = 0.13f * (1 - 0.45f * std::exp (std::min (front, 0.0f) / 9));
        for (int i = 0; i < 3; ++i) back *= 1 + 0.75f * step (1, -1, box (Plan::tabX (i)));
        auto* o = &strip[(size_t) ((py * w + px) * 3)]; o[0] = step (-0.7f, 0.7f, front); o[1] = back * vignette (x, y); o[2] = front > -0.7f ? 0.35f * step (2.2f, 0.4f, std::abs (front - 1.2f)) * vignette (x, y) : 0;
    }
    return false;
    }
    for (size_t i = 0; i < all.size(); ++i) bakeKnob (shapes[i], all[i]);
    for (float& at : dialAt) at = -1;
    for (float& at : riseAt) at = -1;
    for (auto& f : feet) f.area = {};
    for (size_t q = 1; q < all.size(); ++q) if (const int r = Plan::riser (tab, (int) q - 1); r >= 0)
    {
        const auto& n = all[q]; const float far = n.form.wide * 2.2f; auto& f = feet[r];
        f.area = juce::Rectangle<float> ((n.x - far) * k, (n.y - far) * k, 2 * far * k, 2 * far * k).getSmallestIntegerContainer().getIntersection ({ 0, 0, w, h }); f.part.resize ((size_t) (f.area.getWidth() * f.area.getHeight())); auto* o = f.part.data();
        for (int py = f.area.getY(); py < f.area.getBottom(); ++py) for (int px = f.area.getX(); px < f.area.getRight(); ++px) *o++ = 0.42f * std::exp (-std::max (0.0f, distance (n.form, ((float) px + 0.5f) / k - n.x, ((float) py + 0.5f) / k - n.y)) / (n.form.wide * 0.16f));
    }
    return true;
}

// How one knob catches the light. A pixel: coverage, sun, sky, shine, and for glass its body, white and three of rainbow, plus the grain's place.
void Light::bakeKnob (Shape& shape, const Knob& n) const
{
    const bool glossy = open == 2; const float reachX = n.form.wide + 2, reachY = n.form.high + 2;
    shape.area = juce::Rectangle<float> ((n.x - reachX) * k, (n.y - reachY) * k, 2 * reachX * k, 2 * reachY * k).getSmallestIntegerContainer().getIntersection ({ 0, 0, w, h });
    shape.part.assign ((size_t) (shape.area.getWidth() * shape.area.getHeight() * parts), 0); auto* o = shape.part.data();
    const float cs = std::cos (baseAngle), sn = std::sin (baseAngle), ll = 1 / std::sqrt (1 + 0.95f * 0.95f), lx = -cs * ll, ly = -sn * ll, lz = 0.95f * ll, hn = 1 / std::sqrt (lx * lx + ly * ly + sq (lz + 1));
    for (int py = shape.area.getY(); py < shape.area.getBottom(); ++py) for (int px = shape.area.getX(); px < shape.area.getRight(); ++px, o += parts)
    {
        const float x = ((float) px + 0.5f) / k - n.x, y = ((float) py + 0.5f) / k - n.y, d = distance (n.form, x, y), cover = part (0.5f - d * k); if (cover <= 0) continue;
        float gx = x + 0.001f, gy = y + 0.001f; if (n.form.square) { gx = distance (n.form, x + 1, y) - distance (n.form, x - 1, y) + 1e-5f; gy = distance (n.form, x, y + 1) - distance (n.form, x, y - 1) + 1e-5f; }
        const float gl = 1 / std::sqrt (gx * gx + gy * gy); gx *= gl; gy *= gl;
        const float rim = n.form.wide > 90 ? 15.0f : 8.0f, r = std::sqrt (x * x + y * y) / n.form.wide, b = step (rim, 0, -std::min (d, 0.0f)), out = std::sin (b * 1.35f) - (n.form.square ? 0.0f : 0.10f * r * (1 - b)), up = std::cos (b * 1.35f), nl = 1 / std::sqrt (out * out + up * up);
        const float nx = gx * out * nl, ny = gy * out * nl, nz = up * nl, lam = std::max (0.0f, nx * lx + ny * ly + nz * lz) / lz, half = std::max (0.0f, (nx * lx + ny * ly + nz * (lz + 1)) * hn);
        const float all = vignette (n.x + x, n.y + y), fall = fallOff (n.x + x, n.y + y), edge = step (0, -1.4f, d), body = 1.13f * (1 + grain[(size_t) ((py & (grainSize - 1)) * grainSize + (px & (grainSize - 1)))] * 0.04f) * all, keep = glossy ? 1 - 0.5f * edge : 1.0f;
        o[0] = cover * (n.clear ? 0.42f + 0.5f * step (-7, 0, d) : 1.0f); o[1] = body * fall * lam * 1.02f * keep; o[2] = body * (0.20f + 0.10f * nz) * 0.8f * keep; o[3] = std::pow (half, glossy ? 70.0f : 26.0f) * (glossy ? 0.5f : 0.10f) * all * keep;
        if (glossy)
        {
            const float s = (x * cs + y * sn) / n.form.wide, t = step (-0.9f, 1, s), line = 0.16f * step (3.2f, 0, std::abs (-d - 4)) * all, moon = n.clear ? step (-11, -2, d) * step (0.0f, 0.9f, s) * all * 1.1f : n.form.square ? 0.0f : step (0.55f, 0.93f, r) * step (0.1f, 0.95f, s) * (1 - step (0.93f, 1, r)) * all;
            o[4] = 0.5f * edge * fall * all * (0.55f + 0.95f * t); o[5] = 0.5f * edge * fall * all * 0.05f * t + 0.95f * line;
            const auto tint = mix (RGB { 0.9f, 0.9f, 0.9f }, rainbow ((n.clear ? (x + y) / n.form.wide * 0.4f : y / n.form.wide * 0.45f) + 0.55f), 0.55f) * moon; o[6] = tint.r; o[7] = tint.g; o[8] = tint.b;
        }
    }
}

//============================================================================== light and shadow
void Light::leaves()        // two branches between the light and Shade: one near the surface and sharper, one far away
{
    gw = (Plan::wide + 2 * margin) / cell + 2; gh = (Plan::high + 2 * margin) / cell + 2; int64_t seed = 11; const auto next = [&seed] { seed = (seed * 16807) % 2147483647; return (float) ((double) seed / 2147483647.0); };
    const auto grow = [&] (float haze, int branches, float size)
    {
        juce::Image im (juce::Image::ARGB, gw, gh, true, juce::SoftwareImageType());
        {
            juce::Graphics g (im); g.addTransform (juce::AffineTransform::translation (margin, margin).scaled (1.0f / cell)); g.setColour (juce::Colours::black);
            for (int b = 0; b < branches; ++b)
            {
                float x = ((float) b + 0.3f + next() * 0.4f) / (float) branches * 1650 - 60, y = -90 + next() * 60, a = 0.5f + next() * 1.5f; if (b % 5 == 4) { x = 1540; y = next() * 800; a = 2.6f + next() * 0.9f; }
                for (int i = 0; i < 8; ++i)
                {
                    const float nx = x + std::cos (a) * size * 0.5f, ny = y + std::sin (a) * size * 0.5f; g.drawLine (x, y, nx, ny, 5 - (float) i * 0.25f);
                    for (float s : { -1.0f, 1.0f })
                    {
                        const float l = size * (0.75f + next() * 0.5f) * (1 - (float) i * 0.025f), wide = l * 0.24f, turn = a + s * (0.7f + next() * 0.35f);
                        juce::Path leaf; leaf.startNewSubPath (0, 0); leaf.quadraticTo (l * 0.4f, -wide * 1.5f, l, 0); leaf.quadraticTo (l * 0.4f, wide * 1.5f, 0, 0); g.fillPath (leaf, juce::AffineTransform::rotation (turn).translated (nx, ny));
                    }
                    x = nx; y = ny; a += (next() - 0.45f) * 0.22f;
                }
            }
        }
        std::vector<float> v ((size_t) (gw * gh)); const juce::Image::BitmapData d (im, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x) v[(size_t) (y * gw + x)] = 1 - d.getPixelColour (x, y).getFloatAlpha();
        blur (v, gw, gh, haze / cell); return v;
    };
    const auto leafNear = grow (9, 5, 150), leafFar = grow (24, 4, 230); dapple.resize (leafNear.size());
    for (size_t i = 0; i < dapple.size(); ++i) dapple[i] = mix (0.58f, 1.14f, leafNear[i] * leafFar[i]);
}

// Sheen: light bent by the glass knob, running down the inside of its shadow in thin coloured lines that cross and part.
bool Light::glow (int first, int last)
{
    // The light only depends on how far along and across the shadow a place is, so it's worked out along and across first and then laid into it.
    constexpr int lines = 13, stops = 512, across = 384; constexpr float edge = 1.04f;
    if (! beams.empty()) return true;
    {
    struct Line { float y, sharp; RGB c; }; std::vector<Line> table (lines * stops); std::array<float, stops> fade {};
    for (int i = first; i < std::min (stops, last); ++i)
    {
        const float u = (float) i / (stops - 1), width = 0.016f + 0.10f * u; fade[(size_t) i] = step (0, 0.05f, u) * std::exp (-1.9f * u) * step (1.02f, 0.8f, u) * rainbowAt;
        for (int n = 0; n < lines; ++n)
        {
            const float f = (float) n / 6 - 1, y = f * (0.88f - u * 2.3f) + 0.16f * u * std::sin (u * 9 + f * 5);
            table[(size_t) (i * lines + n)] = { 0.86f * std::sin (y * 1.1f), 1 / width, mix (RGB { 1, 1, 1 }, rainbow (f * 0.42f + u * 0.5f + 0.55f), 0.72f) * (0.02f / width * 1.15f) };
        }
    }
    if (first == 0) ribbon.assign ((size_t) (stops * across * 3), 0);
    for (int i = first; i < std::min (stops, last); ++i) for (int j = 0; j < across; ++j)
    {
        const float u = (float) i / (stops - 1), v = ((float) j / (across - 1) * 2 - 1) * edge, seen = fade[(size_t) i] * step (edge, 0.86f, std::abs (v)); if (seen <= 0) continue;
        RGB c = rainbow (v * 0.25f + u * 0.6f + 0.5f) * 0.085f;
        for (int n = 0; n < lines; ++n) { const auto& l = table[(size_t) (i * lines + n)]; const float d = (v - l.y) * l.sharp; if (d * d < 9) c = c + l.c * std::exp (-d * d); }
        auto* o = &ribbon[(size_t) ((i * across + j) * 3)]; o[0] = c.r * seen; o[1] = c.g * seen; o[2] = c.b * seen;
    }
    }
    if (last < stops) return false;
    const float length = Plan::lengths (2).big, r = Plan::sizeR, ex = Plan::sizeX + dirX * length, ey = Plan::sizeY + dirY * length;
    beamArea = juce::Rectangle<float>::leftTopRightBottom ((std::min (Plan::sizeX, ex) - r) * 0.5f, (std::min (Plan::sizeY, ey) - r) * 0.5f, (std::max (Plan::sizeX, ex) + r) * 0.5f, (std::max (Plan::sizeY, ey) + r) * 0.5f).getSmallestIntegerContainer().expanded (1);
    bw = beamArea.getWidth(); bh = beamArea.getHeight(); beams.assign ((size_t) (bw * bh * 3), 0);
    {
        for (int j = 0; j < bh; ++j) for (int i = 0; i < bw; ++i)
        {
            const float x = (float) (beamArea.getX() + i) * 2 - Plan::sizeX, y = (float) (beamArea.getY() + j) * 2 - Plan::sizeY, u = (x * dirX + y * dirY) / length, v = (y * dirX - x * dirY) / r;
            if (u <= 0 || u >= 1 || std::abs (v) >= edge) continue;
            const float at = u * (stops - 1), over = (v / edge + 1) * 0.5f * (across - 1); const int m = (int) at, n = std::min (across - 2, (int) over); const float fu = at - (float) m, fv = over - (float) n;
            const auto *a = &ribbon[(size_t) ((m * across + n) * 3)], *b = a + across * 3; auto* o = &beams[(size_t) ((j * bw + i) * 3)]; for (int c = 0; c < 3; ++c) o[c] = mix (mix (a[c], a[c + 3], fv), mix (b[c], b[c + 3], fv), fu);
        }
    }
    ribbon = {}; return true;
}

Light::Reach Light::reach (const Cast& n, float y, float dx, float dy) const
{
    const float end = n.length * soft * 2.2f + 0.8f, spread = n.form.wide * 1.05f + end, qy = y - n.y; if (n.length < 1 || qy < std::min (0.0f, dy * n.length) - spread || qy > std::max (0.0f, dy * n.length) + spread) return { w, 0 };
    // Only near the line the shadow runs along: a long, slanted one leaves most of its box alone.
    float lo = std::min (0.0f, dx * n.length), hi = std::max (0.0f, dx * n.length); if (dy > 0.02f) { lo = std::max (lo, (qy - spread) / dy * dx); hi = std::min (hi, (qy + spread) / dy * dx); }
    return { juce::jmax (0, (int) ((n.x + lo - spread) * k)), juce::jmin (w, (int) ((n.x + hi + spread) * k) + 2) };
}

// How much of the light each pixel of a row misses. The edge gets softer the further the shadow has travelled.
void Light::shade (std::vector<float>& mask, int row, const Cast* casts, int count, int from, int to) const
{
    const float y = ((float) row + 0.5f) / k;
    for (int c = 0; c < count; ++c)
    {
        const auto& n = casts[c]; const float end = n.length * soft * 2.2f + 0.8f, qy = y - n.y; const auto span = reach (n, y, dirX, dirY); const int a = juce::jmax (from, span.from), b = juce::jmin (to, span.to);
        if (! n.form.square)        // the same as below without a branch, so the compiler does several pixels at once
        {
            auto* m = mask.data(); const float dx = dirX, dy = dirY, sharp = soft, r = n.form.wide, len = n.length, dark = n.dark, each = 1 / k, x0 = 0.5f / k - n.x, over = 1 / r;
            for (int px = a; px < b; ++px)
            {
                const float qx = x0 + (float) px * each, along = qx * dx + qy * dy, e = std::min (std::max (along, 0.0f), len), ux = qx - dx * e, uy = qy - dy * e, d = std::sqrt (ux * ux + uy * uy) - r;
                const float past = std::min (std::max ((along - len) * over, 0.0f), 1.0f), near = 0.8f + e * sharp, wide = near + (end - near) * past * past * (3 - 2 * past), t = std::min (std::max ((wide - d) / (2 * wide), 0.0f), 1.0f);
                m[px] = std::max (m[px], dark * t * t * (3 - 2 * t));
            }
            continue;
        }
        for (int px = a; px < b; ++px)
        {
            const float qx = ((float) px + 0.5f) / k - n.x, along = qx * dirX + qy * dirY, e = juce::jlimit (0.0f, n.length, along), d = distance (n.form, qx - dirX * e, qy - dirY * e), past = part ((along - n.length) / n.form.wide), wide = mix (0.8f + e * soft, end, past * past * (3 - 2 * past));
            if (d < wide) { const float m = n.dark * (d <= -wide ? 1.0f : step (wide, -wide, d)); if (m > mask[(size_t) px]) mask[(size_t) px] = m; }
        }
    }
}

void Light::turnTo (int tab) { if (tab == open) return; std::swap (static_cast<Sheet&> (*this), kept[open]); open = tab; std::swap (static_cast<Sheet&> (*this), kept[open]); }

const juce::Image& Light::render (const Scene& s, float scale)
{
    turnTo (s.tab); if (stage == done && scale == k && s == drawn) return picture;
    changed.clear(); const double start = juce::Time::getMillisecondCounterHiRes();
    // While something moves, only the places it and its shadow leave or reach are drawn again.
    if (stage == done && scale == k && drawn.solid == s.solid) { const auto old = drawn; drawn = s; draw (s, old, true, 0, 0); }
    else { make (s, scale, 0); changed.push_back ({ 0, 0, (float) Plan::wide, (float) Plan::high }); }
    lastWork = (float) (juce::Time::getMillisecondCounterHiRes() - start);
    return picture;
}

bool Light::ahead (const Scene& s, float scale, double milliseconds)
{
    const int was = open; turnTo (s.tab);
    // Dials that move meanwhile are quickly put right once it's shown, so they don't make it start over.
    const bool alike = stage >= light && k == scale && drawn.solid == s.solid, ready = (alike && stage == done) || make (alike ? Scene (drawn) : s, scale, juce::Time::getMillisecondCounterHiRes() + milliseconds);
    turnTo (was); return ready;
}

// The whole picture, from wherever it had got to. Stops when the time is up, or not at all if that's 0.
bool Light::make (const Scene& s, float scale, double until)
{
    constexpr int some = 16;
    if (scale != laid) layGround (scale);
    if (scale != k || stage == empty) { layOut (scale); stage = ground; row = 0; }
    if (stage >= light && ! (stage != done && s == drawn)) { stage = light; row = 0; }
    drawn = s;
    while (stage != done)
    {
        if (stage == ground) { bake (row, std::min (h, row + some)); if ((row += some) >= h) { stage = rest; row = 0; } }
        else if (stage == rest) { if (bakeRest (row++)) { stage = light; row = 0; } }
        else if (stage == light) { if (s.tab != 2 || glow (row, row + 32)) { stage = rows; row = 0; } else row += 32; }
        else { draw (s, s, false, row, std::min (h, row + some)); if ((row += some) >= h) { lift(); stage = done; } }
        if (until > 0 && juce::Time::getMillisecondCounterHiRes() > until) break;
    }
    return stage == done;
}

void Light::draw (const Scene& s, const Scene& old, bool some, int first, int last)
{
    constexpr float softness[] { 0.012f, 0.075f, 0.03f }; soft = softness[s.tab];
    const auto [length, small] = Plan::lengths (s.tab); const int knobs = Plan::rounds (s.tab);
    struct Job { std::vector<juce::Rectangle<int>> moved; std::vector<Cast> casts; } jobs[2]; Cast casts[14] { { Plan::sizeX, Plan::sizeY, { Plan::sizeR, Plan::sizeR, false }, length } }; for (int i = 0; i < knobs; ++i) { const auto n = Plan::round (s.tab, i); casts[i + 1] = { n.x, n.y, { n.r, n.r, n.square }, small * std::min (1.0f, n.r / Plan::buttonR) };
        // Coming up out of the surface: closer to the eye the taller it stands, so a touch larger, with a longer shadow.
        if (const int r = Plan::riser (s.tab, i); r >= 0) { const float up = s.rise[r], size = n.r * (0.92f + 0.08f * up); auto& c = casts[i + 1]; const float tall = c.length; c.form = { size, size, n.square }; c.length = tall * up; c.dark = step (0, 0.12f, up);
            if (some && old.rise[r] != up) { auto& job = jobs[r == 2]; job.moved.push_back (feet[r].area); auto before = c; const float was = n.r * (0.92f + 0.08f * old.rise[r]); before.form = { was, was, n.square }; before.length = tall * old.rise[r]; job.casts.push_back (before); job.casts.push_back (c); }
            if (riseAt[r] != up) { riseAt[r] = up; bakeKnob (shapes[i + 1], { n.x, n.y, c.form }); } } }
    const int all = knobs + Plan::dials (s.tab);
    for (int i = 0; i < Plan::dials (s.tab); ++i)
    {
        const Knob cap { Plan::dialX (s.tab, i), Plan::dialY (s.dial[i]), { Plan::capWide, Plan::capHigh, true }, s.tab == 2 }; casts[knobs + 1 + i] = { cap.x, cap.y, cap.form, small * 0.6f };
        if (some && old.dial[i] != s.dial[i]) { jobs[0].moved.push_back (shapes[knobs + 1 + i].area); auto before = casts[knobs + 1 + i]; before.y = Plan::dialY (old.dial[i]); jobs[0].casts.push_back (before); jobs[0].casts.push_back (casts[knobs + 1 + i]); }
        if (dialAt[i] != s.dial[i]) { dialAt[i] = s.dial[i]; bakeKnob (shapes[knobs + 1 + i], cap); if (some) jobs[0].moved.push_back (shapes[knobs + 1 + i].area); }
    }
    Cast onto = casts[0]; onto.length = length - small;         // the Size knob's shadow, on top of the other knobs
    if (s.tab == 2)
    {
        if (gloss.empty()) gloss.resize (1900);
        for (size_t i = 0; i < gloss.size(); ++i) gloss[i] = 0.085f * (std::exp (-sq (((float) i - 430) / 170)) + 0.45f * std::exp (-sq (((float) i - 1210) / 70)));
    }

    const auto t = tints (s.tab); const RGB lit = t.surface * t.sun, shadowed = t.surface * t.sky, shine = mix (t.sun, RGB { 0.6f, 0.85f, 1 }, 0.5f);
    for (int which = 0; which < (some ? 2 : 1); ++which)
    {
    const auto& moved = jobs[which].moved; const auto& movedCasts = jobs[which].casts; const auto area = layers[which].area; if (some && (moved.empty() || area.isEmpty())) continue;
    std::vector<juce::Rectangle<int>> touched (moved.size() + movedCasts.size());
    const juce::Image::BitmapData out (some ? layers[which].image : picture, juce::Image::BitmapData::readWrite); const int left = some ? area.getX() : 0, top = some ? area.getY() : 0;
    {
        std::vector<float> mask ((size_t) w), extra ((size_t) w * 3), leaf ((size_t) w, 1.0f), upper ((size_t) w), coarse ((size_t) gw), red ((size_t) w), green ((size_t) w), blue ((size_t) w), sunRow ((size_t) w), skyRow ((size_t) w);
        const auto put = [&] (int px, int py, RGB c)
        {
            const int dither = dust[(size_t) ((py & (grainSize - 1)) * grainSize + (px & (grainSize - 1)))]; auto* p = out.getPixelPointer (px - left, py - top);
            const auto tone = [&] (float v) { return (juce::uint8) ((film[(size_t) std::min (8191.0f, v * 4096)] + dither) >> 8); };
            reinterpret_cast<juce::PixelARGB*> (p)->setARGB (255, tone (c.r), tone (c.g), tone (c.b));
        };
        for (int py = some ? top : first; py < (some ? area.getBottom() : last); ++py)
        {
            Reach places[32] { { 0, w } }; int count = 1;
            if (some)
            {
                count = 0; const float y = ((float) py + 0.5f) / k;
                for (size_t i = 0; i < touched.size(); ++i)
                {
                    Reach a { 0, 0 }; if (i >= moved.size()) a = reach (movedCasts[i - moved.size()], y, dirX, dirY); else if (py >= moved[i].getY() && py < moved[i].getBottom()) a = { moved[i].getX(), moved[i].getRight() };
                    a = { std::max (a.from, area.getX()), std::min (a.to, area.getRight()) }; if (a.from >= a.to) continue;
                    places[count++] = a; const juce::Rectangle<int> spot (a.from, py, a.to - a.from, 1); touched[i] = touched[i].isEmpty() ? spot : touched[i].getUnion (spot);
                }
                std::sort (places, places + count, [] (const Reach& a, const Reach& b) { return a.from < b.from; }); int kept = 0;
                for (int i = 1; i < count; ++i) if (places[i].from <= places[kept].to + 8) places[kept].to = std::max (places[kept].to, places[i].to); else places[++kept] = places[i];
                if (count > 0) count = kept + 1;
            }
            for (int spot = 0; spot < count; ++spot)
            {
            const int x0 = places[spot].from, x1 = places[spot].to;
            const float y = ((float) py + 0.5f) / k; std::fill (mask.begin() + x0, mask.begin() + x1, 0.0f); shade (mask, py, casts, all + 1, x0, x1);
            if (s.tab == 1)
            {
                const float gy = (y + margin) / cell; const int j = (int) gy; const float v = gy - (float) j; const auto* a = &dapple[(size_t) (j * gw)];
                for (int i = 0; i < gw; ++i) coarse[(size_t) i] = mix (a[i], a[i + gw], v);
                for (int px = x0; px < x1; ++px) { const auto* c = &coarse[(size_t) leafAt[(size_t) px]]; leaf[(size_t) px] = c[0] + (c[1] - c[0]) * leafPart[(size_t) px]; }
            }
            if (s.tab == 2)
            {
                const float by = y / 2 - (float) beamArea.getY(); const int j = (int) by; const bool inside = by >= 0 && j < bh - 1;
                for (int px = x0; px < x1; ++px)
                {
                    const float x = ((float) px + 0.5f) / k, u = x * 0.82f + y * 0.57f, m = mask[(size_t) px] * s.solid, g = gloss[(size_t) std::min (1898.0f, u)] * (1 - 0.6f * m); auto* e = &extra[(size_t) px * 3]; e[0] = shine.r * g; e[1] = shine.g * g; e[2] = shine.b * g;
                    const float bx = x / 2 - (float) beamArea.getX(); const int i = (int) bx; if (! inside || bx < 0 || i >= bw - 1 || m <= 0) continue;
                    const float fx = bx - (float) i, fy = by - (float) j; const auto *a = &beams[(size_t) ((j * bw + i) * 3)], *b = a + bw * 3; for (int c = 0; c < 3; ++c) e[c] += m * mix (mix (a[c], a[c + 3], fx), mix (b[c], b[c + 3], fx), fy);
                }
            }
            // Where a riser stands the surface around it is a little dimmer, the more the taller it is.
            const auto *a = &sun[(size_t) (py * w)], *b = &sky[(size_t) (py * w)];
            for (int r = 0; r < 3; ++r) if (const auto& f = feet[r]; py >= f.area.getY() && py < f.area.getBottom())
            {
                if (a != sunRow.data()) { std::copy (a + x0, a + x1, sunRow.begin() + x0); std::copy (b + x0, b + x1, skyRow.begin() + x0); a = sunRow.data(); b = skyRow.data(); }
                const auto* o = &f.part[(size_t) ((py - f.area.getY()) * f.area.getWidth())] - f.area.getX(); const float up = s.rise[r];
                for (int px = std::max (x0, f.area.getX()); px < std::min (x1, f.area.getRight()); ++px) { const float d = o[px] * up; sunRow[(size_t) px] *= 1 - 0.55f * d; skyRow[(size_t) px] *= (1 - 0.55f * d) * (1 - d); }
            }
            auto *cr = red.data(), *cg = green.data(), *cb = blue.data(); const auto *mk = mask.data(), *lf = leaf.data();
            for (int px = x0; px < x1; ++px)
            {
                const float d = mk[px] * s.solid, l = a[px] * (1 - 0.97f * d) * lf[px], m = b[px] * (1 - 0.35f * d);
                cr[px] = lit.r * l + shadowed.r * m; cg[px] = lit.g * l + shadowed.g * m; cb[px] = lit.b * l + shadowed.b * m;
            }
            if (s.tab == 2) for (int px = x0; px < x1; ++px) { const auto* e = &extra[(size_t) px * 3]; cr[px] += e[0]; cg[px] += e[1]; cb[px] += e[2]; }
            if (py < stripRows) for (int px = x0; px < x1; ++px) { const auto* q = &strip[(size_t) ((py * w + px) * 3)]; const float e = (1 - q[0]) * q[1] + q[2]; cr[px] = t.surface.r * e + cr[px] * q[0]; cg[px] = t.surface.g * e + cg[px] * q[0]; cb[px] = t.surface.b * e + cb[px] * q[0]; }
            {
                const auto* table = film.data(); const auto* dots = &dust[(size_t) ((py & (grainSize - 1)) * grainSize)]; auto* p = reinterpret_cast<juce::PixelARGB*> (out.getPixelPointer (x0 - left, py - top));
                const auto look = [table] (float v, int d) { return (juce::uint8) ((table[(int) std::min (8191.0f, v * 4096)] + d) >> 8); };
                for (int px = x0; px < x1; ++px, ++p) { const int d = dots[px & (grainSize - 1)]; p->setARGB (255, look (cr[px], d), look (cg[px], d), look (cb[px], d)); }
            }

            for (int n = 0; n <= all; ++n)              // and the knobs on top
            {
                const auto& box = shapes[n].area; if (py < box.getY() || py >= box.getBottom() || x1 <= box.getX() || x0 >= box.getRight()) continue;
                const int from = std::max (x0, box.getX()), to = std::min (x1, box.getRight());
                const int riser = n > 0 && n <= knobs ? Plan::riser (s.tab, n - 1) : -1; const float up = riser < 0 ? 1.0f : s.rise[riser]; if (up <= 0) continue;
                const float solidity = step (0.02f, 0.5f, up); onto.length = length - small * up;
                if (n > 0) { std::fill (upper.begin() + from, upper.begin() + to, 0.0f); shade (upper, py, &onto, 1, from, to); }
                const auto* o = &shapes[n].part[(size_t) (((py - box.getY()) * box.getWidth() + from - box.getX()) * parts)]; const float rim = 0.12f + 0.5f * rainbowAt;
                for (int px = from; px < to; ++px, o += parts)
                {
                    if (o[0] <= 0) continue;
                    const float d = n > 0 ? upper[(size_t) px] * s.solid : 0.0f, li = leaf[(size_t) px], l = o[1] * (1 - 0.97f * d) * li, m = o[2] * (1 - 0.35f * d), h2 = o[3] * (1 - d) * li;
                    RGB c = lit * l + shadowed * m + t.sun * h2 + t.surface * o[4] + RGB { o[5] + o[6] * rim, o[5] * 1.04f + o[7] * rim, o[5] * 1.07f + o[8] * rim };
                    if (up < 1)         // still low: its top is the surface it comes out of
                    {
                        const float gl = a[px] * (1 - 0.97f * d) * li, gm = b[px] * (1 - 0.35f * d); RGB g { lit.r * gl + shadowed.r * gm, lit.g * gl + shadowed.g * gm, lit.b * gl + shadowed.b * gm }; if (s.tab == 2) { const auto* q = &extra[(size_t) px * 3]; g = g + RGB { q[0], q[1], q[2] }; } c = mix (g, c, solidity);
                    }
                    if (o[0] < 1)       // the very edge: mixed with the surface behind it
                    {
                        const float e = (n > knobs && s.tab == 2 ? std::max (upper[(size_t) px], 0.55f * mask[(size_t) px]) : mask[(size_t) px]) * s.solid, gl = a[px] * (1 - 0.97f * e) * li, gm = b[px] * (1 - 0.35f * e); RGB g { lit.r * gl + shadowed.r * gm, lit.g * gl + shadowed.g * gm, lit.b * gl + shadowed.b * gm }; if (s.tab == 2) { const auto* q = &extra[(size_t) px * 3]; g = g + RGB { q[0], q[1], q[2] }; } c = mix (g, c, o[0]);
                    }
                    put (px, py, c);
                }
            }
            }
        }
    }
    for (auto& t : touched) if (! t.isEmpty()) changed.push_back (t.toFloat() / k);
    }
}

// The two small pictures that lie on top, cut out of the whole one.
void Light::lift()
{
        const Scene& s = drawn; const float small = Plan::lengths (s.tab).small;
        const float side = Plan::cutR * 2.2f + 2, x = std::min (Plan::cutX (s.tab) - side, Plan::dialX (s.tab, 0) - Plan::capWide - 4), right = Plan::dialX (s.tab, Plan::dials (s.tab) - 1) + Plan::capWide + small * 0.6f + 12, up = Plan::dialHalf + 8;
        juce::Rectangle<float> places[2] { { x, Plan::sizeY - up, right - x, 2 * up + small * 0.2f + 8 }, {} };
        if (s.tab == 2) { const float foot = Plan::buttonR * 2.2f + 2, dx = Plan::knobX (2, Plan::droneAt); places[1] = { dx - foot, Plan::rowY - foot, 2 * foot + small * 0.75f, 2 * foot + 8 }; }
        for (int i = 0; i < 2; ++i)
        {
            auto& [image, area] = layers[i]; area = (places[i] * k).getSmallestIntegerContainer().getIntersection ({ 0, 0, w, h }); if (area.isEmpty()) { image = {}; continue; }
            image = juce::Image (juce::Image::ARGB, area.getWidth(), area.getHeight(), false); const juce::Image::BitmapData from (picture, juce::Image::BitmapData::readOnly), to (image, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < to.height; ++y) std::memcpy (to.getLinePointer (y), from.getPixelPointer (area.getX(), area.getY() + y), (size_t) (to.width * to.pixelStride));
        }
}
