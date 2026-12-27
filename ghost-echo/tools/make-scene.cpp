// Packs raw frames (rgb24 on stdin) into the film format of Source/SceneFilm.h.
//   g++ -O3 -std=c++17 tools/make-scene.cpp -o make-scene
//   ffmpeg ... -f rawvideo -pix_fmt rgb24 - | ./make-scene 864 736 60 6.0 Resources/scene.film
#include "../Source/SceneFilm.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
using namespace film;

static void toPicture (const std::vector<std::uint8_t>& rgb, int w, int h, Picture& p)
{
    p.setSize (w, h);
    auto clip = [] (float v) { return (std::uint8_t) std::clamp (v + 0.5f, 0.0f, 255.0f); };
    std::vector<float> cb ((size_t) (w * h / 4)), cr (cb.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const auto* c = rgb.data() + 3 * (y * w + x);
            const float r = c[0], g = c[1], b = c[2], l = 0.299f * r + 0.587f * g + 0.114f * b;
            p.plane[0].row (y)[x] = clip (l);
            const auto i = (size_t) ((y / 2) * (w / 2) + x / 2);
            cb[i] += 0.25f * 0.564f * (b - l); cr[i] += 0.25f * 0.713f * (r - l);
        }
    for (size_t i = 0; i < cb.size(); ++i) { p.plane[1].data[i] = clip (128 + cb[i]); p.plane[2].data[i] = clip (128 + cr[i]); }
}

static int difference (const Plane& a, int ax, int ay, const Plane& b, int bx, int by, int best)
{
    int sum = 0;
    for (int y = 0; y < 16 && sum < best; ++y)
        for (int x = 0; x < 16; ++x) sum += std::abs ((int) a.row (ay + y)[ax + x] - (int) b.row (by + y)[bx + x]);
    return sum;
}

static void leftOver (const Plane& want, const Plane& have, int x, int y, const float* steps, Block& b)
{
    const auto& c = waves().c;
    float t[8][8] {}, o[8][8] {};
    for (int r = 0; r < 8; ++r) for (int k = 0; k < 8; ++k) for (int n = 0; n < 8; ++n)
        t[r][k] += c[k][n] * ((float) want.row (y + r)[x + n] - (float) have.row (y + r)[x + n]);
    for (int k = 0; k < 8; ++k) for (int r = 0; r < 8; ++r) for (int n = 0; n < 8; ++n) o[k][n] += c[k][r] * t[r][n];
    b.count = 0;
    for (int i = 0; i < 64; ++i)
    {
        const float v = o[zigzag[i] >> 3][zigzag[i] & 7] / steps[i];
        const int q = (int) (std::abs (v) + (i == 0 ? 0.42f : 0.32f));      // small leftovers are let go
        b.value[i] = v < 0 ? -q : q;
        if (q != 0) b.count = i + 1;
    }
}

int main (int argc, char** argv)
{
    if (argc < 6) return 1;
    const int w = std::atoi (argv[1]), h = std::atoi (argv[2]), rate = std::atoi (argv[3]);
    const float quality = (float) std::atof (argv[4]);
    const Steps steps (quality);
    Picture want, before, now;
    now.setSize (w, h);
    before = now;
    Habits habits;
    Writer out;
    auto bit = [&out] (Odds& o, int v) { v = v != 0; out.bit (o, v); return v; };
    std::vector<std::uint8_t> rgb ((size_t) (w * h * 3));
    int frames = 0;
    double error = 0;
    while (std::fread (rgb.data(), 1, rgb.size(), stdin) == rgb.size())
    {
        toPicture (rgb, w, h, want);
        std::swap (before, now);
        std::vector<char> above ((size_t) (w / tile), 0);
        for (int y = 0; y < h; y += tile)
        {
            char left = 0;
            int px = 0, py = 0;
            for (int x = 0; x < w; x += tile)
            {
                Tile t;
                int best = difference (want.plane[0], x, y, before.plane[0], x, y, 1 << 30) - 48;     // staying put is cheapest
                auto consider = [&] (int dx, int dy)
                {
                    const int sx = x + dx, sy = y + dy;
                    if (sx < 0 || sy < 0 || sx > w - 16 || sy > h - 16) return;
                    const int d = difference (want.plane[0], x, y, before.plane[0], sx, sy, best);
                    if (d < best) { best = d; t.dx = dx; t.dy = dy; }
                };
                if (best > 200)
                {
                    consider (px, py);
                    for (int dy = -10; dy <= 10; ++dy) for (int dx = -10; dx <= 10; ++dx) consider (dx, dy);
                }
                px = t.dx; py = t.dy;
                t.same = false;
                Tile bare = t;
                bare.same = true;
                showTile (bare, steps, before, now, x, y);
                int count = 0;
                for (int i = 0; i < 4; ++i) { leftOver (want.plane[0], now.plane[0], x + 8 * (i & 1), y + 8 * (i >> 1), steps.value[0], t.block[i]); count += t.block[i].count; }
                for (int p = 1; p < 3; ++p) { leftOver (want.plane[p], now.plane[p], x / 2, y / 2, steps.value[1], t.block[3 + p]); count += t.block[3 + p].count; }
                t.same = count == 0 && t.dx == 0 && t.dy == 0;
                auto& up = above[(size_t) (x / tile)];
                packTile (out, habits, t, left + up, bit);
                showTile (t, steps, before, now, x, y);
                left = up = t.same ? 0 : 1;
            }
        }
        for (size_t i = 0; i < want.plane[0].data.size(); ++i) { const double d = (double) want.plane[0].data[i] - now.plane[0].data[i]; error += d * d; }
        ++frames;
    }
    out.finish();
    auto* f = std::fopen (argv[5], "wb");
    std::fwrite ("GHFM", 1, 4, f);
    for (int v : { w, h, frames, rate, (int) (quality * 1000.0f) }) { const std::uint8_t b[4] = { (std::uint8_t) v, (std::uint8_t) (v >> 8), (std::uint8_t) (v >> 16), (std::uint8_t) (v >> 24) }; std::fwrite (b, 1, 4, f); }
    std::fwrite (out.bytes.data(), 1, out.bytes.size(), f);
    std::fclose (f);
    std::printf ("%d frames, %.2f MB, PSNR %.1f dB\n", frames, (double) out.bytes.size() / 1e6, 10.0 * std::log10 (255.0 * 255.0 / (error / frames / (w * h) + 1e-9)));

    // Play it back and make sure it matches what was just written.
    std::vector<std::uint8_t> file (24 + out.bytes.size());
    f = std::fopen (argv[5], "rb"); const auto got = std::fread (file.data(), 1, file.size(), f); std::fclose (f);
    Player player (file.data(), got);
    player.show (frames - 1);
    const bool same = player.picture().plane[0].data == now.plane[0].data && player.picture().plane[1].data == now.plane[1].data;
    std::printf ("%s\n", same ? "plays back exactly" : "PLAYBACK DIFFERS");
    return same ? 0 : 1;
}
