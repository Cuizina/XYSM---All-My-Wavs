#pragma once
#include <juce_graphics/juce_graphics.h>
#include <cmath>
#include <vector>

// The logo as a stretchy skin that someone pinches from behind and pulls away from you.
// The middle goes back in depth, so it gets smaller and drags everything around it along, and the
// walls of the hole catch the light from above: the upper wall is in shade, the lower one is lit.
class Pinch
{
public:
    // Smaller and smaller copies, so that what is far away stays smooth.
    void load (const juce::Image& picture)
    {
        juce::Image im = picture.convertedToFormat (juce::Image::ARGB);
        Level first; first.w = im.getWidth(); first.h = im.getHeight(); first.p.resize ((size_t) (first.w * first.h) * 4);
        const juce::Image::BitmapData data (im, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < first.h; ++y) for (int x = 0; x < first.w; ++x)
        {
            const auto* c = reinterpret_cast<const juce::PixelARGB*> (data.getPixelPointer (x, y)); auto* q = &first.p[(size_t) (y * first.w + x) * 4];
            q[0] = c->getRed(); q[1] = c->getGreen(); q[2] = c->getBlue(); q[3] = c->getAlpha();
        }
        levels.push_back (std::move (first));
        for (int i = 0; i < 6; ++i)
        {
            const auto& big = levels.back(); Level s; s.w = big.w / 2; s.h = big.h / 2; s.p.resize ((size_t) (s.w * s.h) * 4);
            for (int y = 0; y < s.h; ++y) for (int x = 0; x < s.w; ++x) for (int k = 0; k < 4; ++k)
            {
                auto at = [&] (int dx, int dy) { return big.p[(size_t) ((2 * y + dy) * big.w + 2 * x + dx) * 4 + (size_t) k]; };
                s.p[(size_t) (y * s.w + x) * 4 + (size_t) k] = 0.25f * (at (0, 0) + at (1, 0) + at (0, 1) + at (1, 1));
            }
            levels.push_back (std::move (s));
        }
    }

    // `amount` is 0 (flat) to about 1 (all the way in). The shadow is an eighth of the size.
    void draw (float amount, int width, juce::Image& out, juce::Image& shadow) const
    {
        const auto& full = levels[0];
        const int height = width * full.h / full.w;
        out = juce::Image (juce::Image::ARGB, width, height, true);
        const float half = (float) full.w * 0.5f, perPixel = 2.0f / (float) width;      // the half width of the logo is 1
        // Pushed the other way, as when it springs back, it bulges out a little.
        const float deep = amount < 0 ? 1.2f * amount : 7.3f * amount + 9.6f * amount * amount * amount;

        // Where on the skin each distance from the middle on screen comes from.
        constexpr int steps = 2048; constexpr float reach = 1.35f;
        std::vector<float> source (steps + 1), depth (steps + 1), slope (steps + 1);
        auto z = [deep] (float r) { return deep * std::exp (-std::pow (r / 0.34f, 1.25f)); };
        float r = 0;
        for (int i = 0; i <= steps; ++i)
        {
            const float want = reach * (float) i / (float) steps;
            float high = std::max (r, want) * 8 + 0.1f, low = r;
            for (int k = 0; k < 24; ++k) { const float m = 0.5f * (low + high); (m / (1 + z (m)) < want ? low : high) = m; }
            r = 0.5f * (low + high);
            source[(size_t) i] = r; depth[(size_t) i] = z (r); slope[(size_t) i] = (z (std::max (0.0f, r - 0.01f)) - z (r + 0.01f)) / 0.02f;
        }

        std::vector<float> tints (257 * 3);         // shade goes to deep pink rather than to black
        for (int i = 0; i <= 256; ++i) { const float s = (float) i / 256; tints[(size_t) i * 3] = std::pow (s, 0.45f); tints[(size_t) i * 3 + 1] = std::pow (s, 1.5f); tints[(size_t) i * 3 + 2] = std::pow (s, 0.95f); }

        const juce::Image::BitmapData to (out, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < height; ++y)
        {
            const float v = ((float) y + 0.5f - (float) height * 0.5f) * perPixel;
            for (int x = 0; x < width; ++x)
            {
                const float u = ((float) x + 0.5f - (float) width * 0.5f) * perPixel, d = std::sqrt (u * u + v * v);
                const float at = std::min ((float) steps - 0.01f, d / reach * (float) steps); const int i = (int) at; const float f = at - (float) i;
                auto read = [&] (const std::vector<float>& t) { return t[(size_t) i] + f * (t[(size_t) i + 1] - t[(size_t) i]); };
                const float from = read (source), back = read (depth), steep = read (slope), grow = d > 1.0e-3f ? from / d : 1 + deep;

                const float sx = half + u * grow * half, sy = (float) full.h * 0.5f + v * grow * half;
                if (sx < 0 || sy < 0 || sx >= (float) full.w || sy >= (float) full.h) continue;
                float c[4]; sample (sx, sy, std::log2 (std::max (1.0f, grow * perPixel * half)), c);
                if (c[3] < 0.5f) continue;

                float shade = 1, light = 0;
                if (back > 0.001f)
                {
                    const float dx = d > 1.0e-5f ? u / d : 0, dy = d > 1.0e-5f ? v / d : 0;
                    // Folds that run into the hole, deeper where the skin is pulled harder.
                    const float pull = std::min (1.0f, steep * 0.075f);
                    const float angle = pull > 0.01f ? std::atan2 (v, u) : 0;
                    const float fold = pull <= 0.01f ? 0 : (0.55f * std::sin (angle * 9 + 0.6f) + 0.45f * std::sin (angle * 14 + 2.1f)) * pull * std::min (1.0f, from * 5);
                    const float tilt = std::min (1.0f, steep * 0.09f) * (0.45f * dx + 0.9f * dy) + 0.5f * fold;
                    shade = (1 - 0.62f * std::max (0.0f, -tilt)) / (1 + 0.16f * back);
                    light = 0.34f * std::max (0.0f, tilt) / (1 + 0.35f * back);
                }
                static constexpr float pale[3] = { 255, 217, 233 };
                const float* tint = &tints[(size_t) juce::jlimit (0, 256, (int) (shade * 256 + 0.5f)) * 3];
                juce::uint8 q[3]; const float a = c[3] / 255;
                for (int k = 0; k < 3; ++k)
                {
                    float value = c[k] * tint[k]; value += (pale[k] * a - value) * light;
                    q[k] = (juce::uint8) juce::jlimit (0.0f, c[3], value + 0.5f);
                }
                reinterpret_cast<juce::PixelARGB*> (to.getPixelPointer (x, y))->setARGB ((juce::uint8) c[3], q[0], q[1], q[2]);
            }
        }

        // The shadow under it: its outline, small and blurred, so it follows the skin.
        const int sw = width / 8 + 8, sh = height / 8 + 8; std::vector<float> a ((size_t) (sw * sh), 0.0f), b (a);
        for (int y = 0; y < height / 8; ++y) for (int x = 0; x < width / 8; ++x)
            a[(size_t) ((y + 4) * sw + x + 4)] = reinterpret_cast<const juce::PixelARGB*> (to.getPixelPointer (x * 8 + 4, y * 8 + 4))->getAlpha();
        const int blur = std::max (1, width / 400);
        for (int pass = 0; pass < 4; ++pass)
        {
            const int step = pass % 2 ? sw : 1;
            for (int y = 0; y < sh; ++y) for (int x = 0; x < sw; ++x)
            {
                float sum = 0; const int here = pass % 2 ? y : x, end = pass % 2 ? sh : sw;
                for (int k = -blur; k <= blur; ++k) if (here + k >= 0 && here + k < end) sum += a[(size_t) (y * sw + x + k * step)];
                b[(size_t) (y * sw + x)] = sum / (float) (2 * blur + 1);
            }
            std::swap (a, b);
        }
        shadow = juce::Image (juce::Image::ARGB, sw, sh, true);
        const juce::Image::BitmapData under (shadow, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < sh; ++y) for (int x = 0; x < sw; ++x)
        {
            juce::PixelARGB p ((juce::uint8) (a[(size_t) (y * sw + x)] * 0.42f), 178, 42, 105); p.premultiply();
            *reinterpret_cast<juce::PixelARGB*> (under.getPixelPointer (x, y)) = p;
        }
    }

    float shape() const { return (float) levels[0].h / (float) levels[0].w; }

private:
    struct Level { int w = 0, h = 0; std::vector<float> p; };

    void sample (float x, float y, float level, float* out) const
    {
        const int low = std::min ((int) level, (int) levels.size() - 1), high = std::min (low + 1, (int) levels.size() - 1);
        const float mix = std::min (1.0f, level - (float) low);
        between (levels[(size_t) low], x / (float) (1 << low), y / (float) (1 << low), out);
        if (mix < 0.01f || high == low) return;
        float b[4]; between (levels[(size_t) high], x / (float) (1 << high), y / (float) (1 << high), b);
        for (int k = 0; k < 4; ++k) out[k] += mix * (b[k] - out[k]);
    }
    static void between (const Level& l, float x, float y, float* out)
    {
        x = juce::jlimit (0.0f, (float) l.w - 1.001f, x - 0.5f); y = juce::jlimit (0.0f, (float) l.h - 1.001f, y - 0.5f);
        const int ix = (int) x, iy = (int) y; const float fx = x - (float) ix, fy = y - (float) iy;
        const float *a = &l.p[(size_t) (iy * l.w + ix) * 4], *b = a + l.w * 4;
        for (int k = 0; k < 4; ++k) out[k] = (a[k] * (1 - fx) + a[k + 4] * fx) * (1 - fy) + (b[k] * (1 - fx) + b[k + 4] * fx) * fy;
    }
    std::vector<Level> levels;
};
