#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

// A small film format for the hidden scene, so the plugin needs no video player and looks
// the same on every computer. Each frame is described as changes to the one before: 16 x 16
// tiles that stay, tiles that moved, and what is left over, stored the way JPEG does it and
// packed with an adaptive range coder. tools/make-scene.cpp writes these files.
namespace film
{
constexpr int tile = 16;

// ---- Packing numbers into bytes ----------------------------------------------------
using Odds = std::uint16_t;                          // how likely a 0 is, out of 4096
constexpr Odds even = 2048;

struct Writer
{
    std::vector<std::uint8_t> bytes;
    std::uint64_t low = 0;
    std::uint32_t range = 0xffffffffu;
    std::uint8_t cache = 0;
    std::uint64_t pending = 1;

    void bit (Odds& odds, int value)
    {
        const std::uint32_t split = (range >> 12) * odds;
        if (value == 0) { range = split; odds = (Odds) (odds + ((4096 - odds) >> 5)); }
        else            { low += split; range -= split; odds = (Odds) (odds - (odds >> 5)); }
        while (range < (1u << 24)) { range <<= 8; shift(); }
    }
    void shift()
    {
        if ((std::uint32_t) low < 0xff000000u || (low >> 32) != 0)
        {
            const auto carry = (std::uint8_t) (low >> 32);
            auto out = cache;
            do { bytes.push_back ((std::uint8_t) (out + carry)); out = 0xff; } while (--pending != 0);
            cache = (std::uint8_t) ((std::uint32_t) low >> 24);
        }
        ++pending;
        low = (std::uint64_t) ((std::uint32_t) low << 8);
    }
    void finish() { for (int i = 0; i < 5; ++i) shift(); }
};

struct Reader
{
    const std::uint8_t* at = nullptr; const std::uint8_t* end = nullptr;
    std::uint32_t range = 0xffffffffu, code = 0;

    void open (const std::uint8_t* data, size_t size)
    {
        at = data + 1; end = data + size;
        range = 0xffffffffu; code = 0;
        for (int i = 0; i < 4; ++i) code = (code << 8) | next();
    }
    std::uint8_t next() { return at < end ? *at++ : (std::uint8_t) 0; }
    int bit (Odds& odds)
    {
        const std::uint32_t split = (range >> 12) * odds;
        int value;
        if (code < split) { range = split; odds = (Odds) (odds + ((4096 - odds) >> 5)); value = 0; }
        else              { code -= split; range -= split; odds = (Odds) (odds - (odds >> 5)); value = 1; }
        while (range < (1u << 24)) { range <<= 8; code = (code << 8) | next(); }
        return value;
    }
};

// What has been seen so far, which is what makes the packing tight.
struct Habits
{
    Odds same[3], moved[3], move[2][24], used[2][3], more[2][64], zero[2][64][3], size[2][64][16], sign;
    Habits()
    {
        auto* p = reinterpret_cast<Odds*> (this);
        for (size_t i = 0; i < sizeof (Habits) / sizeof (Odds); ++i) p[i] = even;
    }
};

// Whole numbers from 0: a run of 1s, then a 0. Big ones switch to plain binary.
template <typename Coder, typename BitFn>
int number (Coder&, Odds* odds, int limit, int value, BitFn bit)
{
    int n = 0;
    while (n < limit && bit (odds[n], value > n) != 0) ++n;
    if (n < limit) return n;
    int bits = 0;
    Odds flat = even;
    auto plain = [&] (int v) { flat = even; return bit (flat, v); };
    const int rest = value - limit + 1;
    while (plain ((rest >> (bits + 1)) > 0 ? 1 : 0) != 0 && bits < 14) ++bits;
    int out = 1;
    for (int i = bits - 1; i >= 0; --i) out = (out << 1) | plain ((rest >> i) & 1);
    return out - 1 + limit;
}

// ---- Pictures ----------------------------------------------------------------------
struct Plane
{
    int w = 0, h = 0;
    std::vector<std::uint8_t> data;
    void setSize (int width, int height, std::uint8_t v) { w = width; h = height; data.assign ((size_t) (w * h), v); }
    std::uint8_t* row (int y) { return data.data() + (size_t) y * (size_t) w; }
    const std::uint8_t* row (int y) const { return data.data() + (size_t) y * (size_t) w; }
};

// Brightness at full size; the two colour planes at half size.
struct Picture
{
    Plane plane[3];
    void setSize (int w, int h)
    {
        plane[0].setSize (w, h, 0);
        plane[1].setSize (w / 2, h / 2, 128);
        plane[2].setSize (w / 2, h / 2, 128);
    }
};

constexpr int zigzag[64] = { 0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
                             35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };

struct Waves
{
    float c[8][8];
    Waves()
    {
        for (int k = 0; k < 8; ++k)
            for (int n = 0; n < 8; ++n)
                c[k][n] = (float) (std::cos ((2 * n + 1) * k * 3.14159265358979 / 16.0) * (k == 0 ? std::sqrt (0.125) : 0.5));
    }
};
inline const Waves& waves() { static const Waves w; return w; }

// Fine detail is stored a little more roughly than broad shapes.
inline float stepSize (int plane, int place, float quality)
{
    const int k = zigzag[place];
    const float far = (float) ((k & 7) + (k >> 3));
    return quality * (plane == 0 ? 1.0f : 1.25f) * (0.6f + 0.10f * far);
}

struct Block { int count = 0; int value[64] {}; };        // in zigzag order; count = last used + 1

template <typename Coder, typename BitFn>
void packBlock (Coder& coder, Habits& h, Block& b, int plane, int near, BitFn bit)
{
    const int k = plane == 0 ? 0 : 1;
    if (bit (h.used[k][near], b.count > 0) == 0) { b.count = 0; return; }
    int before = 0;
    for (int i = 0; i < 64; ++i)
    {
        const int v = b.value[i], size = v < 0 ? -v : v;
        int now = 0;
        if (bit (h.zero[k][i][before], size > 0) != 0)
        {
            now = 1 + number (coder, h.size[k][i], 14, size - 1, bit);
            if (bit (h.sign, v < 0) != 0) now = -now;
            b.value[i] = now;
            if (i == 63 || bit (h.more[k][i], b.count > i + 1) == 0) { b.count = i + 1; return; }
        }
        else
            b.value[i] = 0;
        before = now == 0 ? 0 : (now == 1 || now == -1) ? 1 : 2;
    }
    b.count = 64;
}

// Adds what is left over to the moved tile.
inline void addBlock (const Block& b, const float* steps, std::uint8_t* out, int stride)
{
    if (b.count == 0) return;
    const auto& c = waves().c;
    float across[8][8] {};
    bool rowUsed[8] {};
    for (int i = 0; i < b.count; ++i)
        if (b.value[i] != 0)
        {
            const int row = zigzag[i] >> 3, col = zigzag[i] & 7;
            const float v = (float) b.value[i] * steps[i];
            for (int x = 0; x < 8; ++x) across[row][x] += v * c[col][x];
            rowUsed[row] = true;
        }
    float sum[8][8] {};
    for (int r = 0; r < 8; ++r)
        if (rowUsed[r])
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) sum[y][x] += c[r][y] * across[r][x];
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x)
        {
            const float v = (float) out[y * stride + x] + sum[y][x] + 0.5f;
            out[y * stride + x] = v <= 0.0f ? (std::uint8_t) 0 : v >= 255.0f ? (std::uint8_t) 255 : (std::uint8_t) v;
        }
}

inline void moveTile (const Plane& from, Plane& to, int x, int y, int size, int dx, int dy)
{
    auto within = [] (int v, int top) { return v < 0 ? 0 : v > top ? top : v; };
    const int sx = within (x + dx, from.w - size), sy = within (y + dy, from.h - size);
    for (int i = 0; i < size; ++i)
        std::memcpy (to.row (y + i) + x, from.row (sy + i) + sx, (size_t) size);
}

struct Tile { bool same = true; int dx = 0, dy = 0; Block block[6]; };      // 4 of brightness, 2 of colour

template <typename Coder, typename BitFn>
void packTile (Coder& coder, Habits& h, Tile& t, int near, BitFn bit)
{
    t.same = bit (h.same[near], ! t.same) == 0;
    if (t.same) { t.dx = t.dy = 0; for (auto& b : t.block) b.count = 0; return; }
    if (bit (h.moved[near], t.dx != 0 || t.dy != 0) != 0)
        for (int axis = 0; axis < 2; ++axis)
        {
            int& d = axis == 0 ? t.dx : t.dy;
            const int folded = number (coder, h.move[axis], 24, d > 0 ? 2 * d - 1 : -2 * d, bit);
            d = (folded & 1) != 0 ? (folded + 1) / 2 : -folded / 2;
        }
    else
        t.dx = t.dy = 0;
    int used = 0;
    for (int i = 0; i < 6; ++i)
    {
        packBlock (coder, h, t.block[i], i < 4 ? 0 : 1, i == 0 || i == 4 ? 0 : used > 0 ? 2 : 1, bit);
        used = t.block[i].count;
    }
}

struct Steps
{
    float value[2][64];
    explicit Steps (float quality) { for (int p = 0; p < 2; ++p) for (int i = 0; i < 64; ++i) value[p][i] = stepSize (p, i, quality); }
};

inline void showTile (const Tile& t, const Steps& steps, const Picture& before, Picture& now, int x, int y)
{
    moveTile (before.plane[0], now.plane[0], x, y, 16, t.dx, t.dy);
    for (int p = 1; p < 3; ++p) moveTile (before.plane[p], now.plane[p], x / 2, y / 2, 8, t.dx / 2, t.dy / 2);
    if (t.same) return;
    for (int i = 0; i < 4; ++i) addBlock (t.block[i], steps.value[0], now.plane[0].row (y + 8 * (i >> 1)) + x + 8 * (i & 1), now.plane[0].w);
    for (int p = 1; p < 3; ++p) addBlock (t.block[3 + p], steps.value[1], now.plane[p].row (y / 2) + x / 2, now.plane[p].w);
}

// ---- Playing -----------------------------------------------------------------------
// The file: "GHFM", width, height, frames, frames per second, quality x 1000, then one packed stream.
class Player
{
public:
    Player (const void* data, size_t size)
    {
        const auto* p = static_cast<const std::uint8_t*> (data);
        if (size < 24 || std::memcmp (p, "GHFM", 4) != 0) return;
        auto word = [p] (int i) { return (int) p[4 * i] | (int) p[4 * i + 1] << 8 | (int) p[4 * i + 2] << 16 | (int) p[4 * i + 3] << 24; };
        width = word (1); height = word (2); frames = word (3); rate = word (4);
        steps = std::make_unique<Steps> ((float) word (5) / 1000.0f);
        start = p + 24; length = size - 24;
        rewind();
    }

    bool isValid() const { return frames > 0; }
    void rewind()
    {
        now.setSize (width, height);
        before = now;
        habits = std::make_unique<Habits>();
        reader.open (start, length);
        current = -1;
    }

    // Unpacks up to and including this frame. Returns false when there was nothing new.
    bool show (int frame)
    {
        if (frame >= frames) frame = frames - 1;
        if (! isValid() || frame == current) return false;
        if (frame < current) rewind();
        while (current < frame) step();
        return true;
    }

    const Picture& picture() const { return now; }
    int width = 0, height = 0, frames = 0, rate = 60, current = -1;

private:
    void step()
    {
        std::swap (before, now);
        auto bit = [this] (Odds& o, int) { return reader.bit (o); };
        std::vector<char> above ((size_t) (width / tile), 0);
        for (int y = 0; y < height; y += tile)
        {
            char left = 0;
            for (int x = 0; x < width; x += tile)
            {
                auto& up = above[(size_t) (x / tile)];
                packTile (reader, *habits, scratch, left + up, bit);
                showTile (scratch, *steps, before, now, x, y);
                left = up = scratch.same ? 0 : 1;
            }
        }
        ++current;
    }

    const std::uint8_t* start = nullptr;
    size_t length = 0;
    std::unique_ptr<Steps> steps;
    std::unique_ptr<Habits> habits;
    Reader reader;
    Picture before, now;
    Tile scratch;
};
}
