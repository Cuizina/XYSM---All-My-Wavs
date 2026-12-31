#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Puts a moving picture together pixel by pixel and hands it over finished. The system's own drawing is slow at
// gradients inside moving shapes, above all on a Mac.
//
// What stands still is drawn the normal way, only when it changes: `under` goes behind the moving shapes and `over`
// on top of them. Everything here is in the screen's own pixels.
struct Quick
{
    using Rect = juce::Rectangle<float>;
    using Pixels = std::vector<juce::uint32>;
    juce::Rectangle<int> area; int w = 0, h = 0; float k = 0, left = 0, top = 0;

    // `where`: on the page, whose corner is the corner of a pixel. True when the still parts have to be drawn again.
    bool place (float pixels, Rect where, float around, const juce::String& looks)
    {
        const auto now = (where.expanded (around) * pixels).getSmallestIntegerContainer(); const auto all = looks + " " + where.toString() + " " + juce::String (pixels, 5);
        if (all == key) return false;
        key = all; k = pixels; left = where.getX() * k - (float) now.getX(); top = where.getY() * k - (float) now.getY();
        if (now.getWidth() != w || now.getHeight() != h) { w = now.getWidth(); h = now.getHeight(); out = juce::Image (juce::Image::ARGB, w, h, false); }
        area = now; return true;
    }
    // Draws one of the still parts. The corner of `where` is 0, 0.
    template <class Draw> void still (Pixels& to, Draw draw)
    {
        juce::Image im (juce::Image::ARGB, w, h, true); { juce::Graphics g (im); g.addTransform (juce::AffineTransform::scale (k).translated (left, top)); draw (g); }
        const juce::Image::BitmapData d (im, juce::Image::BitmapData::readOnly); to.resize ((size_t) (w * h)); for (int y = 0; y < h; ++y) std::memcpy (row (to, y), d.getLinePointer (y), (size_t) w * 4);
        if (&to == &over) { spans.assign ((size_t) h, {}); for (int y = 0; y < h; ++y) findSpans (y); }
    }
    Pixels under, over;

    //============================================================================== the moving part
    // The edge of a shape: a height for every quarter of a column.
    struct Edge { std::vector<float> at[4]; float high = 0, low = 0; std::vector<std::pair<float, float>> part; };      // part: its highest and lowest point, 16 columns at a time
    // Points `step` apart from left to right, from `start` on, in pixels. The first point reaches back to the left side.
    // Backwards: from right to left, with `start` counted from the right.
    template <class Height> void trace (Edge& e, float start, float step, int count, Height height, bool backwards = false) const
    {
        points.resize ((size_t) count); for (int i = 0; i < count; ++i) points[(size_t) i] = height (i);
        const float each = 1 / step, first = std::min (start, -2.0f), stretch = 1 / (start + step - first); e.high = 1e9f; e.low = -1e9f;
        for (int s = 0; s < 4; ++s)
        {
            e.at[s].resize ((size_t) w); auto* to = e.at[s].data(); const float from = ((float) s + 0.5f) / 4 - start;
            for (int x = 0; x < w; ++x)
            {
                float t = ((float) x + from) * each; int i = juce::jlimit (0, count - 2, (int) t); t = i == 0 ? ((float) x + from + start - first) * stretch : t - (float) i;
                const float y = points[(size_t) i] + (points[(size_t) i + 1] - points[(size_t) i]) * juce::jlimit (0.0f, 1.0f, t); to[backwards ? w - 1 - x : x] = y; e.high = std::min (e.high, y); e.low = std::max (e.low, y);
            }
        }
        e.part.resize ((size_t) blocks());
        for (int b = 0; b < blocks(); ++b)
        {
            float high = 1e9f, low = -1e9f; for (auto& at : e.at) for (int x = b * 16, end = std::min (w, x + 16); x < end; ++x) { high = std::min (high, at[(size_t) x]); low = std::max (low, at[(size_t) x]); }
            e.part[(size_t) b] = { high, low };
        }
    }
    // One color for every row.
    static void rows (std::vector<juce::uint32>& to, int h, float top, float tall, const juce::ColourGradient& g)
    { to.resize ((size_t) h); for (int y = 0; y < h; ++y) to[(size_t) y] = g.getColourAtPosition (juce::jlimit (0.0, 1.0, (double) (((float) y + 0.5f - top) / tall))).getARGB(); }

    void begin() { now = under; }
    // Everything under the edge (or above it), between two heights.
    void fill (const Edge& e, const std::vector<juce::uint32>& colours, float from, float to, bool above = false, float alpha = 1)
    {
        const float *a = e.at[0].data(), *b = e.at[1].data(), *c = e.at[2].data(), *d = e.at[3].data();
        if (above) to = std::min (to, e.low); else from = std::max (from, e.high);
        for (int y = std::max (0, (int) std::floor (from)), end = std::min (h, (int) std::ceil (to)); y < end; ++y)
        {
            const float part = std::min (to, (float) y + 1) - std::max (from, (float) y); auto* p = row (now, y); const auto colour = colours[(size_t) y];
            const bool whole = above ? (float) y + 1 <= e.high : (float) y >= e.low;
            if (whole) { bar (y, part * alpha, colour, 0, w); continue; }
            // Rows at the ends of the range: `part` of them at most.
            const float down = above ? -1.0f : 1.0f, base = above ? (float) -y : (float) y + 1, scale = 64 * alpha;
            const juce::uint32 rb = colour & 0xff00ff, ag = (colour >> 8) & 0xff00ff; const float most = part; int full = 0;
            for (int i = 0; i <= blocks(); ++i)
            {
                const int x0 = i * 16, x1 = std::min (w, x0 + 16); const auto edge = i < blocks() ? e.part[(size_t) i] : std::pair<float, float> (0, 0);
                if (i < blocks() && (above ? (float) y + 1 <= edge.first : (float) y >= edge.second)) continue;       // all of it is inside
                bar (y, part * alpha, colour, full, std::min (x0, w)); full = x1;
                if (i == blocks() || (above ? (float) y >= edge.second : (float) y + 1 <= edge.first)) continue;        // none of it is
                for (int x = x0; x < x1; ++x)
                {
                    const auto cover = [=] (float v) { const float in = base - down * v; return in < 0 ? 0.0f : in > most ? most : in; };
                    const auto n = (juce::uint32) (int) ((cover (a[x]) + cover (b[x]) + cover (c[x]) + cover (d[x])) * scale + 0.5f);
                    p[x] = blend (p[x], rb, ag, n);
                }
            }
        }
    }
    void line (float from, float to, juce::Colour c)       // straight across
    { for (int y = std::max (0, (int) std::floor (from)), end = std::min (h, (int) std::ceil (to)); y < end; ++y) bar (y, (std::min (to, (float) y + 1) - std::max (from, (float) y)) * c.getFloatAlpha(), c.withAlpha (1.0f).getARGB(), 0, w); }

    // A line through points that go from left to right, drawn several times: the widest first.
    struct Stroke { float wide; juce::Colour colour; };
    void stroke (const std::vector<juce::Point<float>>& p, std::initializer_list<Stroke> strokes)
    {
        // Only the rows near the line are looked at, 16 columns at a time.
        const float reach = strokes.begin()->wide * 0.5f + 0.5f; near.assign ((size_t) blocks(), { h, 0 }); far.resize ((size_t) (w * h));        // far: how far every pixel is from the line, squared
        const auto rowsOf = [&] (juce::Point<float> a, juce::Point<float> z) { return std::pair<int, int> (juce::jlimit (0, h, (int) std::floor (std::min (a.y, z.y) - reach)), juce::jlimit (0, h, (int) std::ceil (std::max (a.y, z.y) + reach))); };
        const auto columnsOf = [&] (juce::Point<float> a, juce::Point<float> z) { return std::pair<int, int> (juce::jlimit (0, w, (int) std::floor (a.x - reach)), juce::jlimit (0, w, (int) std::ceil (z.x + reach))); };
        for (size_t i = 0; i + 1 < p.size(); ++i)
        {
            const auto y = rowsOf (p[i], p[i + 1]), x = columnsOf (p[i], p[i + 1]); if (x.first >= x.second || y.first >= y.second) continue;
            for (int b = x.first / 16; b <= (x.second - 1) / 16; ++b) { auto& n = near[(size_t) b]; n = { std::min (n.first, y.first), std::max (n.second, y.second) }; }
        }
        for (int b = 0; b < blocks(); ++b) for (int y = near[(size_t) b].first; y < near[(size_t) b].second; ++y) { auto* o = far.data() + (size_t) y * (size_t) w; std::fill (o + b * 16, o + std::min (w, b * 16 + 16), 1e6f); }
        for (size_t i = 0; i + 1 < p.size(); ++i)
        {
            const auto a = p[i], d = p[i + 1] - a; const float inv = 1 / std::max (1e-6f, d.x * d.x + d.y * d.y);
            const auto rows = rowsOf (a, p[i + 1]), columns = columnsOf (a, p[i + 1]); const int x0 = columns.first, x1 = columns.second;
            for (int y = rows.first; y < rows.second; ++y)
            {
                auto* o = far.data() + (size_t) y * (size_t) w; const float dy = (float) y + 0.5f - a.y;
                for (int x = x0; x < x1; ++x) { const float dx = (float) x + 0.5f - a.x; float u = (dx * d.x + dy * d.y) * inv; u = u < 0 ? 0.0f : u > 1 ? 1.0f : u; const float ex = dx - u * d.x, ey = dy - u * d.y, e = ex * ex + ey * ey; o[x] = e < o[x] ? e : o[x]; }
            }
        }
        for (const auto& s : strokes)
        {
            const float half = s.wide * 0.5f + 0.5f, most = std::min (1.0f, s.wide), scale = 256 * s.colour.getFloatAlpha(); const auto c = s.colour.getARGB() | 0xff000000u; const juce::uint32 rb = c & 0xff00ff, ag = (c >> 8) & 0xff00ff;
            const float past = half * half;
            for (int b = 0; b < blocks(); ++b) for (int y = near[(size_t) b].first; y < near[(size_t) b].second; ++y)
            {
                auto* o = row (now, y); const auto* f = far.data() + (size_t) y * (size_t) w; const int x0 = b * 16, x1 = std::min (w, x0 + 16);
                float least = 1e6f; for (int x = x0; x < x1; ++x) least = f[x] < least ? f[x] : least; if (least >= past) continue;
                for (int x = x0; x < x1; ++x) { float in = half - std::sqrt (f[x]); in = in < 0 ? 0.0f : in > most ? most : in; o[x] = blend (o[x], rb, ag, (juce::uint32) (int) (in * scale + 0.5f)); }
            }
        }
    }
    // Puts a still picture on top of what is there.
    void lay (const Pixels& still) { for (size_t i = 0; i < now.size(); ++i) { const auto o = still[i]; const juce::uint32 n = 256 - ((o >> 24) + (o >> 31)); now[i] = o + (((((now[i] & 0xff00ff) * n) >> 8) & 0xff00ff) | ((((now[i] >> 8) & 0xff00ff) * n) & 0xff00ff00)); } }

    // Puts `over` on top and draws the result. `corner`: how round the picture is, cut out of what is under it.
    void finish (juce::Graphics& g, juce::Point<int> origin, const std::vector<juce::uint8>& mask)
    {
        {
            juce::Image::BitmapData d (out, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < h; ++y)
            {
                auto* p = row (now, y); const auto* m = mask.data() + (size_t) y * (size_t) w; const auto* o = row (over, y); const auto& s = spans[(size_t) y];
                const auto cut = [&] (int a, int b) { for (int x = a; x < b; ++x) { const juce::uint32 n = m[x] + (m[x] >> 7); p[x] = ((((p[x] & 0xff00ff) * n + 0x800080) >> 8) & 0xff00ff) | ((((p[x] >> 8) & 0xff00ff) * n + 0x800080) & 0xff00ff00); } };
                const auto lay = [&] (int a, int b) { for (int x = a; x < b; ++x) { const juce::uint32 n = 256 - ((o[x] >> 24) + (o[x] >> 31)); p[x] = o[x] + (((((p[x] & 0xff00ff) * n) >> 8) & 0xff00ff) | ((((p[x] >> 8) & 0xff00ff) * n) & 0xff00ff00)); } };
                const int side = std::min (w / 2, 18 + (int) (16 * k)); const bool round = y < side || y >= h - side; if (round) cut (0, w); else { cut (0, side); cut (w - side, w); }
                lay (0, s.first); lay (s.second, w);
                std::memcpy (d.getLinePointer (y), p, (size_t) w * 4);
            }
        }
        g.setOpacity (1); g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImageTransformed (out, juce::AffineTransform::scale (1 / k).translated ((float) area.getX() / k - (float) origin.x, (float) area.getY() / k - (float) origin.y));
    }

private:
    int blocks() const { return (w + 15) / 16; }
    static juce::uint32 blend (juce::uint32 p, juce::uint32 rb, juce::uint32 ag, juce::uint32 n)       // n: 0 to 256
    { return ((((p & 0xff00ff) * (256 - n) + rb * n + 0x800080) >> 8) & 0xff00ff) | ((((p >> 8) & 0xff00ff) * (256 - n) + ag * n + 0x800080) & 0xff00ff00); }
    void bar (int y, float part, juce::uint32 colour, int from, int to)
    {
        auto* p = row (now, y); const auto n = (juce::uint32) (part * 256 + 0.5f); if (n >= 256) { std::fill (p + from, p + to, colour); return; }
        const juce::uint32 rb = colour & 0xff00ff, ag = (colour >> 8) & 0xff00ff; for (int x = from; x < to; ++x) p[x] = blend (p[x], rb, ag, n);
    }
    juce::uint32* row (Pixels& p, int y) const { return p.data() + (size_t) y * (size_t) w; }
    void findSpans (int y)      // most of a row has nothing on it: what is on its left and on its right
    {
        const auto* o = row (over, y); int from = 0, best = 0, bestAt = w;
        for (int x = 0; x <= w; ++x) if (x == w || (o[x] >> 24) != 0) { if (x - from > best) { best = x - from; bestAt = from; } from = x + 1; }
        spans[(size_t) y] = { bestAt, bestAt + best };
    }
    juce::String key; juce::Image out; Pixels now; std::vector<std::pair<int, int>> spans; mutable std::vector<float> points; std::vector<float> far; std::vector<std::pair<int, int>> near;
};

// Keeps what a component draws as a picture that fits the screen's pixels exactly. JUCE's own (setBufferedToImage) stretches
// it by a fraction of a pixel when the window has an odd size, and a Mac then works out every pixel of it again each time.
struct Kept : juce::CachedComponentImage
{
    explicit Kept (juce::Component& c) : owner (c) {}
    void paint (juce::Graphics& g) override
    {
        const float k = g.getInternalContext().getPhysicalPixelScaleFactor(); const int w = (int) std::ceil ((float) owner.getWidth() * k - 0.01f), h = (int) std::ceil ((float) owner.getHeight() * k - 0.01f); if (w < 1 || h < 1) return;
        if (picture.getWidth() != w || picture.getHeight() != h || ! juce::exactlyEqual (k, scale)) { picture = juce::Image (owner.isOpaque() ? juce::Image::RGB : juce::Image::ARGB, w, h, true); scale = k; ready = false; }
        if (! ready) { ready = true; picture.clear (picture.getBounds()); juce::Graphics to (picture); to.addTransform (juce::AffineTransform::scale (k)); owner.paintEntireComponent (to, true); }
        g.setOpacity (1); g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality); g.drawImageTransformed (picture, juce::AffineTransform::scale (1 / k));
    }
    bool invalidateAll() override { ready = false; return true; }
    bool invalidate (const juce::Rectangle<int>&) override { ready = false; return true; }
    void releaseResources() override { picture = {}; ready = false; }
    juce::Component& owner; juce::Image picture; float scale = 0; bool ready = false;
};
