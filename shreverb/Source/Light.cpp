#include "Light.h"
#include <array>

namespace
{
constexpr float baseAngle = 0.20f;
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
Tints tints (float color)
{
    const RGB warm = linear (0.75f, 0.35f, 0.19f), middle = linear (0.49f, 0.38f, 0.48f), cold = linear (0.18f, 0.36f, 0.55f);
    return { color < 0.5f ? mix (warm, middle, color * 2) : mix (middle, cold, color * 2 - 1), mix (RGB { 1.12f, 1, 0.84f }, RGB { 0.92f, 1, 1.12f }, color), mix (RGB { 0.62f, 0.52f, 0.66f }, RGB { 0.5f, 0.62f, 0.85f }, color) };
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

float Plan::tint (int tab, float c)
{
    constexpr float ends[3][3] = { { 0, 0.12f, 0.8f }, { 0.08f, 0.5f, 0.9f }, { 0.22f, 0.86f, 1 } };
    const auto* e = ends[tab]; return c < 0.5f ? mix (e[0], e[1], c * 2) : mix (e[1], e[2], c * 2 - 1);
}

float Plan::length (float seconds) { return 1180 * std::sqrt (seconds / 20); }
juce::Colour Plan::ink (float color) { return juce::Colour (0xff6b3423).interpolatedWith (color < 0.5f ? juce::Colour (0xff4b3a50) : juce::Colour (0xff1e3c58), color < 0.5f ? color * 2 : 1.0f).interpolatedWith (juce::Colour (0xff4b3a50), color < 0.5f ? 0.0f : 2 - color * 2); }

Light::Light()
{
    // From light to what the screen shows: bright parts roll off gently, like film.
    film.resize (8194);
    for (size_t i = 0; i < film.size(); ++i) { float c = (float) i / 4096; c = c * (1 + c * 0.12f) / (1 + c * 0.32f) * 1.12f; film[i] = (uint16_t) juce::jlimit (0.0f, 65279.0f, std::pow (c, 1 / 2.2f) * 255 * 256); }
    leaves();
}

float Light::distance (bool square, float r, float x, float y)
{
    if (! square) return std::sqrt (x * x + y * y) - r;
    const float a = std::abs (x) - r + 16, b = std::abs (y) - r + 16, c = std::max (a, 0.0f), d = std::max (b, 0.0f); return std::sqrt (c * c + d * d) + std::min (std::max (a, b), 0.0f) - 16;
}

void Light::inRows (int rows, const std::function<void (int, int)>& work)
{
    struct Shared { std::atomic<int> next { 0 }, left { 0 }; juce::WaitableEvent done; }; auto s = std::make_shared<Shared>();
    static constexpr int band = 24; const int bands = (rows + band - 1) / band, helpers = pool.getNumThreads(); s->left = bands;
    // A helper that starts late finds no band left and never touches the work, which may be gone by then.
    const auto* job = &work; const auto run = [s, job, bands, rows] { for (int i; (i = s->next++) < bands;) { (*job) (i * band, juce::jmin (rows, (i + 1) * band)); if (--s->left == 0) s->done.signal(); } };
    for (int i = 0; i < helpers; ++i) pool.addJob (run);
    run(); s->done.wait (-1);
}

//============================================================================== what stays the same until the window changes size
void Light::layOut (float scale)
{
    k = scale; w = juce::roundToInt (Plan::wide * k); h = juce::roundToInt (Plan::high * k); baked = -1;
    leafAt.resize ((size_t) w); leafPart.resize ((size_t) w); for (int px = 0; px < w; ++px) { const float gx = (((float) px + 0.5f) / k + margin) / cell; leafAt[(size_t) px] = (int) gx; leafPart[(size_t) px] = gx - (float) (int) gx; }
    picture = juce::Image (juce::Image::ARGB, w, h, true);      // on a Mac an RGB one would be ARGB too, with an alpha that's easily forgotten
    sun.resize ((size_t) (w * h)); sky.resize ((size_t) (w * h));

    // The grain is so fine that a repeating tile of it can't be seen.
    const auto tile = (size_t) (grainSize * grainSize); grain.resize (tile); relief.resize (tile); dust.resize (tile);
    inRows (grainSize, [this] (int a, int b) { for (int y = a; y < b; ++y) for (int x = 0; x < grainSize; ++x) { grain[(size_t) (y * grainSize + x)] = cloud ((float) x / k * 0.55f, (float) y / k * 0.55f, 5) - 0.5f; dust[(size_t) (y * grainSize + x)] = (juce::uint8) (hash (x + 9000, y) * 255.99f); } });
    const int e = juce::jmax (1, juce::roundToInt (0.35f * k)); const float cs = std::cos (baseAngle), sn = std::sin (baseAngle), to = 0.7f / ((float) e * 2 / k);
    for (int y = 0; y < grainSize; ++y) for (int x = 0; x < grainSize; ++x)
    {
        const auto at = [&] (int i, int j) { return grain[(size_t) (((y + j) & (grainSize - 1)) * grainSize + ((x + i) & (grainSize - 1)))]; };
        relief[(size_t) (y * grainSize + x)] = -to * (cs * (at (e, 0) - at (-e, 0)) + sn * (at (0, e) - at (0, -e)));
    }
}

void Light::bake (int tab)
{
    baked = tab; const bool glossy = tab == 2; const float steep = glossy ? 9.0f : 2.6f;
    std::vector<Knob> all { { Plan::sizeX, Plan::sizeY, Plan::sizeR, 1, false } };
    for (int i = 0; i < Plan::knobs (tab); ++i) { const bool button = tab == 2 && i == Plan::droneAt; all.push_back ({ Plan::knobX (tab, i), Plan::rowY, button ? Plan::buttonR : Plan::knobR, 0, button }); }

    const int cw = Plan::wide / 8 + 2, ch = Plan::high / 8 + 2; std::vector<float> stains ((size_t) (cw * ch));       // large, faint stains
    for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) stains[(size_t) (y * cw + x)] = cloud ((float) (x * 8) * 0.012f + 3, (float) (y * 8) * 0.012f + 3, 4) - 0.5f;

    inRows (h, [&] (int from, int to)
    {
        for (int py = from; py < to; ++py)
        {
            const float y = ((float) py + 0.5f) / k; const int cy = (int) (y / 8); const float ty = y / 8 - (float) cy; const auto* g = &grain[(size_t) ((py & (grainSize - 1)) * grainSize)]; const auto* s = &relief[(size_t) ((py & (grainSize - 1)) * grainSize)];
            for (int px = 0; px < w; ++px)
            {
                const float x = ((float) px + 0.5f) / k; float ao = 1;
                for (const auto& n : all) if (std::abs (y - n.y) < n.r * 2.2f && std::abs (x - n.x) < n.r * 2.2f) ao *= 1 - 0.42f * std::exp (-std::max (0.0f, distance (n.square, n.r, x - n.x, y - n.y)) / (n.r * 0.16f));
                const int cx = (int) (x / 8); const float tx = x / 8 - (float) cx; const auto* c = &stains[(size_t) (cy * cw + cx)]; const float stain = mix (mix (c[0], c[1], tx), mix (c[cw], c[cw + 1], tx), ty);
                const float body = (1 + g[px & (grainSize - 1)] * (glossy ? 0.03f : 0.13f) + stain * 0.16f) * mix (1, ao, 0.55f) * vignette (x, y);
                sun[(size_t) (py * w + px)] = body * fallOff (x, y) * std::max (0.0f, 1 + s[px & (grainSize - 1)] / steep * 1.05f) * 1.02f;
                sky[(size_t) (py * w + px)] = body * 0.30f * ao * 0.8f;
            }
        }
    });

    // The dark strip behind the tabs, and the bright edge of the front sheet.
    stripRows = juce::jmin (h, (int) std::ceil (100 * k)); strip.resize ((size_t) (stripRows * w * 3));
    for (int py = 0; py < stripRows; ++py) for (int px = 0; px < w; ++px)
    {
        const float x = ((float) px + 0.5f) / k, y = ((float) py + 0.5f) / k, a = 84 - y; const auto box = [&] (float tx) { const float p = std::abs (x - tx) - Plan::tabHalf + 16, q = std::abs (y - 70) - 42 + 16; return std::hypot (std::max (p, 0.0f), std::max (q, 0.0f)) + std::min (std::max (p, q), 0.0f) - 16; };
        const float b = box (Plan::tabX (tab)), t = part (0.5f + 0.5f * (b - a) / 14), front = -(mix (b, a, t) - 14 * t * (1 - t)); float back = 0.13f * (1 - 0.45f * std::exp (std::min (front, 0.0f) / 9));
        for (int i = 0; i < 3; ++i) back *= 1 + 0.75f * step (1, -1, box (Plan::tabX (i)));
        auto* o = &strip[(size_t) ((py * w + px) * 3)]; o[0] = step (-0.7f, 0.7f, front); o[1] = back * vignette (x, y); o[2] = front > -0.7f ? 0.35f * step (2.2f, 0.4f, std::abs (front - 1.2f)) * vignette (x, y) : 0;
    }
    for (size_t i = 0; i < all.size(); ++i) bakeKnob (shapes[i], all[i]);
}

// How one knob catches the light. A pixel: coverage, sun, sky, shine, and for glass its body, white and three of rainbow, plus the grain's place.
void Light::bakeKnob (Shape& shape, const Knob& n) const
{
    const bool glossy = baked == 2; const float reach = n.r + 2;
    shape.area = juce::Rectangle<float> ((n.x - reach) * k, (n.y - reach) * k, 2 * reach * k, 2 * reach * k).getSmallestIntegerContainer().getIntersection ({ 0, 0, w, h });
    shape.part.assign ((size_t) (shape.area.getWidth() * shape.area.getHeight() * parts), 0); auto* o = shape.part.data();
    const float cs = std::cos (baseAngle), sn = std::sin (baseAngle), ll = 1 / std::sqrt (1 + 0.95f * 0.95f), lx = -cs * ll, ly = -sn * ll, lz = 0.95f * ll, hn = 1 / std::sqrt (lx * lx + ly * ly + sq (lz + 1));
    for (int py = shape.area.getY(); py < shape.area.getBottom(); ++py) for (int px = shape.area.getX(); px < shape.area.getRight(); ++px, o += parts)
    {
        const float x = ((float) px + 0.5f) / k - n.x, y = ((float) py + 0.5f) / k - n.y, d = distance (n.square, n.r, x, y), cover = part (0.5f - d * k); if (cover <= 0) continue;
        float gx = x + 0.001f, gy = y + 0.001f; if (n.square) { gx = distance (true, n.r, x + 1, y) - distance (true, n.r, x - 1, y) + 1e-5f; gy = distance (true, n.r, x, y + 1) - distance (true, n.r, x, y - 1) + 1e-5f; }
        const float gl = 1 / std::sqrt (gx * gx + gy * gy); gx *= gl; gy *= gl;
        const float rim = n.r > 90 ? 15.0f : 8.0f, r = std::sqrt (x * x + y * y) / n.r, b = step (rim, 0, -std::min (d, 0.0f)), out = std::sin (b * 1.35f) - (n.square ? 0.0f : 0.10f * r * (1 - b)), up = std::cos (b * 1.35f), nl = 1 / std::sqrt (out * out + up * up);
        const float nx = gx * out * nl, ny = gy * out * nl, nz = up * nl, lam = std::max (0.0f, nx * lx + ny * ly + nz * lz) / lz, half = std::max (0.0f, (nx * lx + ny * ly + nz * (lz + 1)) * hn);
        const float all = vignette (n.x + x, n.y + y), fall = fallOff (n.x + x, n.y + y), edge = step (0, -1.4f, d), body = 1.13f * (1 + grain[(size_t) ((py & (grainSize - 1)) * grainSize + (px & (grainSize - 1)))] * 0.04f) * all, keep = glossy ? 1 - 0.5f * edge : 1.0f;
        o[0] = cover; o[1] = body * fall * lam * 1.02f * keep; o[2] = body * (0.20f + 0.10f * nz) * 0.8f * keep; o[3] = std::pow (half, glossy ? 70.0f : 26.0f) * (glossy ? 0.5f : 0.10f) * all * keep;
        if (glossy)
        {
            const float s = (x * cs + y * sn) / n.r, t = step (-0.9f, 1, s), line = 0.16f * step (3.2f, 0, std::abs (-d - 4)) * all, moon = n.square ? 0.0f : step (0.55f, 0.93f, r) * step (0.1f, 0.95f, s) * (1 - step (0.93f, 1, r)) * all;
            o[4] = 0.5f * edge * fall * all * (0.55f + 0.95f * t); o[5] = 0.5f * edge * fall * all * 0.05f * t + 0.95f * line;
            const auto tint = mix (RGB { 0.9f, 0.9f, 0.9f }, rainbow (y / n.r * 0.45f + 0.55f), 0.55f) * moon; o[6] = tint.r; o[7] = tint.g; o[8] = tint.b;
        }
    }
}

//============================================================================== what moves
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
    leafNear = grow (9, 5, 150); leafFar = grow (24, 4, 230); dapple.resize (leafNear.size());
}

void Light::moveLeaves (const Scene& s)
{
    const auto sample = [this] (const std::vector<float>& v, float x, float y)
    {
        x = juce::jlimit (0.0f, (float) gw - 1.001f, x); y = juce::jlimit (0.0f, (float) gh - 1.001f, y); const int i = (int) x, j = (int) y; const auto* p = &v[(size_t) (j * gw + i)];
        return mix (mix (p[0], p[1], x - (float) i), mix (p[gw], p[gw + 1], x - (float) i), y - (float) j);
    };
    const float ax = std::sin (s.time * 0.9f) * 16 * s.stir / cell, ay = std::cos (s.time * 0.7f) * 9 * s.stir / cell, bx = std::sin (s.time * 0.7f + 2) * 26 * s.stir / cell, by = std::cos (s.time * 0.8f + 1) * 14 * s.stir / cell;
    inRows (gh, [&] (int from, int to) { for (int y = from; y < to; ++y) for (int x = 0; x < gw; ++x) dapple[(size_t) (y * gw + x)] = mix (0.58f, 1.14f, sample (leafNear, (float) x + ax, (float) y + ay) * sample (leafFar, (float) x + bx, (float) y + by)); });
}

// Sheen: light bent by the glass knob, running down the inside of its shadow in thin coloured lines that cross and part.
void Light::moveGlow (const Scene& s, float length)
{
    constexpr int lines = 13, stops = 512; struct Line { float y, sharp; RGB c; }; static thread_local std::vector<Line> table; table.resize (lines * stops); std::array<float, stops> fade {};
    for (int i = 0; i < stops; ++i)
    {
        const float u = (float) i / (stops - 1), width = 0.016f + 0.10f * u; fade[(size_t) i] = step (0, 0.05f, u) * std::exp (-1.9f * u) * step (1.02f, 0.8f, u) * s.glow;
        for (int n = 0; n < lines; ++n)
        {
            const float f = (float) n / 6 - 1, y = f * (0.88f - u * 2.3f) + 0.16f * u * std::sin (u * 9 + f * 5 + s.time * 0.8f * s.stir);
            table[(size_t) (i * lines + n)] = { 0.86f * std::sin (y * 1.1f), 1 / width, mix (RGB { 1, 1, 1 }, rainbow (f * 0.42f + u * 0.5f + 0.55f), 0.72f) * (0.02f / width * 1.15f) };
        }
    }
    const float r = Plan::sizeR, ex = Plan::sizeX + dirX * length, ey = Plan::sizeY + dirY * length;
    beamArea = juce::Rectangle<float>::leftTopRightBottom ((std::min (Plan::sizeX, ex) - r) * 0.5f, (std::min (Plan::sizeY, ey) - r) * 0.5f, (std::max (Plan::sizeX, ex) + r) * 0.5f, (std::max (Plan::sizeY, ey) + r) * 0.5f).getSmallestIntegerContainer().expanded (1);
    bw = beamArea.getWidth(); bh = beamArea.getHeight(); beams.assign ((size_t) (bw * bh * 3), 0);
    const auto* t = table.data();
    inRows (bh, [&, t] (int from, int to)
    {
        for (int j = from; j < to; ++j) for (int i = 0; i < bw; ++i)
        {
            const float x = (float) (beamArea.getX() + i) * 2 - Plan::sizeX, y = (float) (beamArea.getY() + j) * 2 - Plan::sizeY, u = (x * dirX + y * dirY) / length, v = (y * dirX - x * dirY) / r;
            if (u <= 0 || u >= 1 || std::abs (v) > 1.04f) continue;
            const int at = (int) (u * (stops - 1)); const float seen = fade[(size_t) at] * step (1.04f, 0.86f, std::abs (v)); if (seen <= 0) continue;
            RGB c = rainbow (v * 0.25f + u * 0.6f + 0.5f) * 0.085f;
            for (int n = 0; n < lines; ++n) { const auto& l = t[at * lines + n]; const float d = (v - l.y) * l.sharp; if (d * d < 9) c = c + l.c * std::exp (-d * d); }
            auto* o = &beams[(size_t) ((j * bw + i) * 3)]; o[0] = c.r * seen; o[1] = c.g * seen; o[2] = c.b * seen;
        }
    });
}

Light::Reach Light::reach (const Cast& n, float y, float dx, float dy) const
{
    const float end = n.length * soft * 2.2f + 0.8f, spread = n.r * 1.05f + end, qy = y - n.y; if (n.length < 1 || qy < std::min (0.0f, dy * n.length) - spread || qy > std::max (0.0f, dy * n.length) + spread) return { w, 0 };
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
        for (int px = a; px < b; ++px)
        {
            const float qx = ((float) px + 0.5f) / k - n.x, along = qx * dirX + qy * dirY, e = juce::jlimit (0.0f, n.length, along), d = distance (n.square, n.r, qx - dirX * e, qy - dirY * e), past = part ((along - n.length) / n.r), wide = mix (0.8f + e * soft, end, past * past * (3 - 2 * past));
            if (d < wide) { const float m = d <= -wide ? 1.0f : step (wide, -wide, d); if (m > mask[(size_t) px]) mask[(size_t) px] = m; }
        }
    }
}

const juce::Image& Light::render (const Scene& s, float scale)
{
    if (scale == k && ready && s == drawn) return picture;
    const double start = juce::Time::getMillisecondCounterHiRes();
    const bool fresh = scale != k || baked != s.tab; if (scale != k) layOut (scale);
    if (baked != s.tab) bake (s.tab);
    // When only the shadows moved, only the places where they are or were are drawn again.
    const bool whole = ! ready || fresh || s.tab == 1 || s.tab != drawn.tab || s.color != drawn.color || s.glow != drawn.glow;
    ready = true; drawn = s;

    constexpr float softness[] { 0.012f, 0.075f, 0.03f }; soft = softness[s.tab]; const float angle = baseAngle + s.sway * 0.16f; dirX = std::cos (angle); dirY = std::sin (angle);
    const float length = Plan::length (s.seconds), low = std::min (0.4f, 60 / length); const int knobs = Plan::knobs (s.tab);
    Cast casts[8] { { Plan::sizeX, Plan::sizeY, Plan::sizeR, length, false } }; for (int i = 0; i < knobs; ++i) { const bool button = s.tab == 2 && i == Plan::droneAt; casts[i + 1] = { Plan::knobX (s.tab, i), Plan::rowY, button ? Plan::buttonR : Plan::knobR, length * low, button }; }
    Cast onto = casts[0]; onto.length = length * (1 - low);         // the Size knob's shadow, on top of the other knobs
    if (s.tab == 1) moveLeaves (s);
    if (s.tab == 2)
    {
        moveGlow (s, length); gloss.resize (1900);
        for (size_t i = 0; i < gloss.size(); ++i) gloss[i] = 0.085f * (std::exp (-sq (((float) i - 430) / 170)) + 0.45f * std::exp (-sq (((float) i - 1210) / 70)));
    }

    const float oldX = beforeX, oldY = beforeY; Cast old[8]; std::copy (before, before + 8, old); std::copy (casts, casts + 8, before); beforeX = dirX; beforeY = dirY;
    std::vector<Reach> spans ((size_t) h, { 0, w }); changed = { 0, 0, Plan::wide, Plan::high };
    if (! whole)
    {
        Reach all { w, 0 }; int top = h, bottom = 0;
        for (int py = 0; py < h; ++py)
        {
            auto& r = spans[(size_t) py]; r = { w, 0 }; const float y = ((float) py + 0.5f) / k;
            for (int i = 0; i <= knobs; ++i) for (const auto& q : { reach (casts[i], y, dirX, dirY), reach (old[i], y, oldX, oldY) }) { r.from = std::min (r.from, q.from); r.to = std::max (r.to, q.to); }
            if (r.from < r.to) { all = { std::min (all.from, r.from), std::max (all.to, r.to) }; top = std::min (top, py); bottom = py + 1; }
        }
        changed = all.from < all.to ? juce::Rectangle<float>::leftTopRightBottom ((float) all.from / k - 1, (float) top / k - 1, (float) all.to / k + 1, (float) bottom / k + 1) : juce::Rectangle<float>();
    }

    const auto t = tints (s.color); const RGB lit = t.surface * t.sun, shadowed = t.surface * t.sky, shine = mix (t.sun, RGB { 0.6f, 0.85f, 1 }, 0.5f);
    const juce::Image::BitmapData out (picture, juce::Image::BitmapData::readWrite);      // most of it stays from last time
    inRows (h, [&] (int from, int to)
    {
        std::vector<float> mask ((size_t) w), extra ((size_t) w * 3), leaf ((size_t) w, 1.0f), upper ((size_t) w), coarse ((size_t) gw), red ((size_t) w), green ((size_t) w), blue ((size_t) w);
        const auto put = [&] (int px, int py, RGB c)
        {
            const int dither = dust[(size_t) ((py & (grainSize - 1)) * grainSize + (px & (grainSize - 1)))]; auto* p = out.getPixelPointer (px, py);
            const auto tone = [&] (float v) { return (juce::uint8) ((film[(size_t) std::min (8191.0f, v * 4096)] + dither) >> 8); };
            reinterpret_cast<juce::PixelARGB*> (p)->setARGB (255, tone (c.r), tone (c.g), tone (c.b));
        };
        for (int py = from; py < to; ++py)
        {
            const auto [x0, x1] = spans[(size_t) py]; if (x0 >= x1) continue;
            const float y = ((float) py + 0.5f) / k; std::fill (mask.begin() + x0, mask.begin() + x1, 0.0f); shade (mask, py, casts, knobs + 1, x0, x1);
            if (s.tab == 1)
            {
                const float gy = (y + margin) / cell; const int j = (int) gy; const float v = gy - (float) j; const auto* a = &dapple[(size_t) (j * gw)];
                for (int i = 0; i < gw; ++i) coarse[(size_t) i] = mix (a[i], a[i + gw], v);
                for (int px = 0; px < w; ++px) { const auto* c = &coarse[(size_t) leafAt[(size_t) px]]; leaf[(size_t) px] = c[0] + (c[1] - c[0]) * leafPart[(size_t) px]; }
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
            const auto *a = &sun[(size_t) (py * w)], *b = &sky[(size_t) (py * w)];
            auto *cr = red.data(), *cg = green.data(), *cb = blue.data(); const auto *mk = mask.data(), *lf = leaf.data();
            for (int px = x0; px < x1; ++px)
            {
                const float d = mk[px] * s.solid, l = a[px] * (1 - 0.97f * d) * lf[px], m = b[px] * (1 - 0.35f * d);
                cr[px] = lit.r * l + shadowed.r * m; cg[px] = lit.g * l + shadowed.g * m; cb[px] = lit.b * l + shadowed.b * m;
            }
            if (s.tab == 2) for (int px = x0; px < x1; ++px) { const auto* e = &extra[(size_t) px * 3]; cr[px] += e[0]; cg[px] += e[1]; cb[px] += e[2]; }
            if (py < stripRows) for (int px = x0; px < x1; ++px) { const auto* q = &strip[(size_t) ((py * w + px) * 3)]; const float e = (1 - q[0]) * q[1] + q[2]; cr[px] = t.surface.r * e + cr[px] * q[0]; cg[px] = t.surface.g * e + cg[px] * q[0]; cb[px] = t.surface.b * e + cb[px] * q[0]; }
            {
                const auto* table = film.data(); const auto* dots = &dust[(size_t) ((py & (grainSize - 1)) * grainSize)]; auto* p = reinterpret_cast<juce::PixelARGB*> (out.getPixelPointer (x0, py));
                const auto look = [table] (float v, int d) { return (juce::uint8) ((table[(int) std::min (8191.0f, v * 4096)] + d) >> 8); };
                for (int px = x0; px < x1; ++px, ++p) { const int d = dots[px & (grainSize - 1)]; p->setARGB (255, look (cr[px], d), look (cg[px], d), look (cb[px], d)); }
            }

            for (int n = 0; n <= knobs; ++n)            // and the knobs on top
            {
                const auto& area = shapes[n].area; if (py < area.getY() || py >= area.getBottom() || x1 <= area.getX() || x0 >= area.getRight()) continue;
                if (n > 0) { std::fill (upper.begin() + area.getX(), upper.begin() + area.getRight(), 0.0f); shade (upper, py, &onto, 1, area.getX(), area.getRight()); }
                const auto* o = &shapes[n].part[(size_t) ((py - area.getY()) * area.getWidth() * parts)]; const float rim = 0.12f + 0.5f * s.glow;
                for (int px = area.getX(); px < area.getRight(); ++px, o += parts)
                {
                    if (o[0] <= 0 || px < x0 || px >= x1) continue;
                    const float d = n > 0 ? upper[(size_t) px] * s.solid : 0.0f, li = leaf[(size_t) px], l = o[1] * (1 - 0.97f * d) * li, m = o[2] * (1 - 0.35f * d), h2 = o[3] * (1 - d) * li;
                    RGB c = lit * l + shadowed * m + t.sun * h2 + t.surface * o[4] + RGB { o[5] + o[6] * rim, o[5] * 1.04f + o[7] * rim, o[5] * 1.07f + o[8] * rim };
                    if (o[0] < 1)       // the very edge: mixed with the surface behind it
                    {
                        const float e = mask[(size_t) px] * s.solid, gl = a[px] * (1 - 0.97f * e) * li, gm = b[px] * (1 - 0.35f * e); RGB g { lit.r * gl + shadowed.r * gm, lit.g * gl + shadowed.g * gm, lit.b * gl + shadowed.b * gm }; if (s.tab == 2) { const auto* q = &extra[(size_t) px * 3]; g = g + RGB { q[0], q[1], q[2] }; } c = mix (g, c, o[0]);
                    }
                    put (px, py, c);
                }
            }
        }
    });
    lastWork = (float) (juce::Time::getMillisecondCounterHiRes() - start);
    return picture;
}
