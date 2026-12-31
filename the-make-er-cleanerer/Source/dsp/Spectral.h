#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Shape.h"
#include "Fft.h"

// Four numbers at once. Visual Studio has no type for that which can be added and multiplied as it is.
#if defined (__clang__) || defined (__GNUC__)
typedef float V4 __attribute__ ((vector_size (16)));
#else
struct V4
{
    V4() = default;
    V4 (float a) : v (_mm_set1_ps (a)) {}
    V4 (float a, float b, float c, float d) : v (_mm_setr_ps (a, b, c, d)) {}
    V4 (__m128 a) : v (a) {}
    float& operator[] (int i) { return f[i]; }
    float operator[] (int i) const { return f[i]; }
    friend V4 operator+ (V4 a, V4 b) { return _mm_add_ps (a.v, b.v); }
    friend V4 operator- (V4 a, V4 b) { return _mm_sub_ps (a.v, b.v); }
    friend V4 operator* (V4 a, V4 b) { return _mm_mul_ps (a.v, b.v); }
    union { __m128 v; float f[4] = {}; };
};
#endif

// The spectral side. It listens through short pictures of the sound (FFT) and finds what sticks out from its
// neighbours. The cutting itself is done by one smooth minimum-phase filter for each channel, so nothing is ever
// heard before the hit that caused it.
//
// A short picture can't tell two bass notes apart, and a short filter can't cut only one of them. So the lows get their
// own: a picture eight times as long, and a row of narrow bells. The two sides fade into each other around 350 Hz.
inline float quickLog2 (float x)       // for x > 0, within a few millionths
{
    juce::int32 i; std::memcpy (&i, &x, 4); const juce::int32 e = (i - 0x3f3504f3) >> 23; i -= e << 23; float m; std::memcpy (&m, &i, 4);      // m: 0.707 to 1.414
    const float t = (m - 1) / (m + 1), t2 = t * t; return (float) e + t * (2.8853900818f + t2 * (0.9617966939f + t2 * (0.5770780164f + t2 * (0.4121985831f + t2 * 0.32059f))));
}
inline float quickDb (float x) { return 3.0102999566f * quickLog2 (x); }
inline float quickExp (float x)
{
    const float y = std::max (x * 1.4426950409f, -120.0f) + 127.0f + 0.5f; const juce::int32 k = (juce::int32) y; const float f = (y - 0.5f - (float) k) * 0.6931471806f; const juce::int32 b = k << 23; float g; std::memcpy (&g, &b, 4);
    return g * (1 + f * (1 + f * (0.5f + f * (0.16666667f + f * (0.041666667f + f * (0.0083333333f + f * 0.0013888889f))))));
}

struct Spectral
{
    static constexpr int perOctave = 24, points = 10 * perOctave + 1;
    static float hz (int i) { return 20.0f * std::exp2 ((float) i / (float) perOctave); }       // 20 Hz to 20.5 kHz

    // One band's own state: how far it cuts at every point of the graph right now, in dB.
    struct Part
    {
        std::array<float, points> cut {}, share {};
        int first = 0, last = points;       // it only works here
        bool busy = false, moved = false;   // moved: what it cut where it was before may still be letting go
        void reach()
        {
            first = 0; last = points; moved = true;
            while (first < points && share[(size_t) first] < 1.0e-4f) ++first;
            while (last > first && share[(size_t) last - 1] < 1.0e-4f) --last;
        }
        bool letGo (int from, int to, float down) { bool any = false; for (int i = from; i < to; ++i) { auto& c = cut[(size_t) i]; c -= c * down; if (std::abs (c) < 0.001f) c = 0; any = any || c != 0; } return any; }
    };

    static constexpr int bells = 30, perBell = 6;         // from 20 Hz, six to an octave
    struct Lane { std::vector<float> now, next, past; std::array<float, points> total {}; std::array<float, bells> from {}, to {}; std::array<Filter::Memory, bells> bellMemory; int write = 0; bool flatNow = true, flatNext = true; std::vector<float> partNow, partNext, seenBlock[3], tailOld, tailNew; bool fresh[3] = {}; int newest = 0; };
    Lane lanes[2];
    Part parts[bandCount];
    int size = 1024, hop = 128, taps = 512;

    void prepare (double sampleRate)
    {
        rate = sampleRate;
        const int order = rate > 150000 ? 12 : rate > 75000 ? 11 : 10;
        size = 1 << order; hop = size / 8; taps = size / 2;
        fft.prepare (order); small.prepare (order - 2);
        for (auto* v : { &spectrumA[0], &spectrumB[0], &spectrumA[1], &spectrumB[1], &work }) v->assign ((size_t) size * 2 + 2, 0.0f);
        window.resize ((size_t) size); for (int i = 0; i < size; ++i) window[(size_t) i] = (float) ((0.5 - 0.5 * std::cos (6.283185307179586 * (i + 0.5) / size)) * 4.0 / size);
        fadeOut.assign ((size_t) taps, 1.0f); for (int i = taps / 2; i < taps; ++i) { const float u = (float) (i - taps / 2) / (float) (taps - taps / 2); fadeOut[(size_t) i] = 0.5f + 0.5f * std::cos (3.14159265f * u); }
        sums.assign ((size_t) size / 2 + 2, 0.0);
        const float bin = (float) (rate / size);
        for (int i = 0; i < points; ++i)
        {
            const float f = hz (i), half = std::max (bin * 0.75f, f * (std::exp2 (0.5f / perOctave) - 1));
            low[i] = std::clamp ((f - half) / bin + 0.5f, 0.0f, (float) (size / 2)); high[i] = std::clamp ((f + half) / bin + 0.5f, low[i] + 0.01f, (float) (size / 2 + 1)); weight[i] = f / (high[i] - low[i]);
        }
        place.resize ((size_t) size / 2 + 1);
        for (int k = 0; k <= size / 2; ++k) place[(size_t) k] = std::clamp ((float) perOctave * std::log2 (std::max (1.0f, (float) k * bin) / 20.0f), 0.0f, (float) points - 1.001f);
        spacing = size / 128;           // the long picture is made from one sample in so many, which is plenty for the lows
        longFft.prepare (longOrder); longWork.assign ((size_t) longSize * 2 + 2, 0.0f);
        for (auto& e : ears) for (auto& c : e.chain) c.ring.assign ((size_t) longSize * 2, 0.0f);
        double all = 0; for (int i = 0; i < longSize; ++i) { const double u = i < rising ? 0.5 * (i + 0.5) / rising : 0.5 + 0.5 * (i - rising + 0.5) / (longSize - rising); longWindow[(size_t) i] = (float) (0.5 - 0.5 * std::cos (6.283185307179586 * u)); all += longWindow[(size_t) i]; }
        for (auto& w : longWindow) w *= (float) (2 / all);
        const float longBin = bin * (float) size / (float) (longSize * spacing);
        for (int i = 0; i < lowPoints; ++i)
        {
            const float f = hz (i), half = std::max (longBin * 0.75f, f * (std::exp2 (0.5f / perOctave) - 1));
            longLow[i] = std::max (0.0f, (f - half) / longBin + 0.5f); longHigh[i] = (f + half) / longBin + 0.5f; longWeight[i] = f / (longHigh[i] - longLow[i]) * bin / longBin;
        }
        for (int i = 0; i < points; ++i) { const float u = smooth ((std::log2 (hz (i) / 250.0f)) / 1.0f); lows[(size_t) i] = 1 - u; }
        for (int i = 0; i < 4; ++i) thin.k[i] = (float) (2 * std::sin (3.141592653589793 * (2 * i + 1) / 16));      // 48 dB per octave from 1.2 kHz, so nothing folds back into the lows
        { const float g = (float) std::tan (3.141592653589793 * 1200 / rate); for (int i = 0; i < 4; ++i) { thin.a1[i] = 1 / (1 + g * (g + thin.k[i])); thin.a2[i] = g * thin.a1[i]; thin.a3[i] = g * thin.a2[i]; } }
        makeBells();
        for (auto& c : lanes) { c.now.assign ((size_t) taps, 0.0f); c.next = c.now; c.past.assign ((size_t) (taps + hop) * 2, 0.0f); c.partNow.assign ((size_t) (4 * hop + 4) * 3, 0.0f); c.partNext = c.partNow; for (auto& b : c.seenBlock) b.assign ((size_t) (4 * hop + 4), 0.0f); c.tailOld.assign ((size_t) (4 * hop + 4), 0.0f); c.tailNew = c.tailOld; }
        mixOld.assign ((size_t) hop, 0.0f); mixNew = mixOld;
        reset();
    }
    void reset()
    {
        for (auto& c : lanes) { for (auto* h : { &c.now, &c.next }) { std::fill (h->begin(), h->end(), 0.0f); (*h)[0] = 1; } std::fill (c.past.begin(), c.past.end(), 0.0f); c.write = taps; for (auto& f : c.fresh) f = false; c.flatNow = c.flatNext = true; c.total.fill (0); c.from.fill (0); c.to.fill (0); for (auto& m : c.bellMemory) m = {}; }
        for (auto& e : ears) { for (auto& c : e.chain) { std::fill (c.ring.begin(), c.ring.end(), 0.0f); for (auto& s : c.s) s = 0; } e.write = e.wait = 0; e.age = 0; for (auto& row : e.power) row.fill (0); }
        for (auto& p : parts) { p.cut.fill (0); p.busy = false; }
        idle = true;
    }

    // The lows of everything that comes in, for the long picture.
    void hear (int source, const float* left, const float* right, int n)
    {
        auto& e = ears[source];
        for (int i = 0; i < n; ++i)
        {
            float x[2] { left[i], right[i] };
            for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k)
            {
                float &s1 = e.chain[c].s[k * 2], &s2 = e.chain[c].s[k * 2 + 1];
                const float v3 = x[c] - s2, v1 = thin.a1[k] * s1 + thin.a2[k] * v3, v2 = s2 + thin.a2[k] * s1 + thin.a3[k] * v3;
                s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; x[c] = v2;
            }
            if (++e.wait < spacing) continue;
            e.wait = 0; for (int c = 0; c < 2; ++c) e.chain[c].ring[(size_t) e.write] = e.chain[c].ring[(size_t) (e.write + longSize)] = x[c];
            e.write = (e.write + 1) % longSize;
        }
    }

    // Looks at the latest `size` samples, from the oldest one on. source: 0 is the sound itself, 1 the sidechain.
    void look (int source, const float* left, const float* right)
    {
        for (auto [from, to] : { std::pair { left, &spectrumA[source] }, { right, &spectrumB[source] } })
        {
            juce::FloatVectorOperations::multiply (to->data(), from, window.data(), size);
            std::fill (to->begin() + size, to->end(), 0.0f); fft.forward (to->data());
        }
        for (int c = 0; c < 3; ++c) seen[source][c] = false;
        if ((ears[source].age++ & 1) == 0) lookLong (source);        // the lows move slowly: every other time is enough
    }

    // One step of one band. drive: how far the band is over its threshold, 0 to about 1.2. up, down: how far to go this step.
    void step (int which, const BandSettings& b, float range, float drive, float up, float down)
    {
        auto& p = parts[which];
        if (range == 0 || drive <= 0) { p.busy = p.letGo (0, points, down); return; }
        const auto& level = levels (b.sidechain ? 1 : 0, b.sidechain ? stereo : b.channel);

        // Sharpness is how narrow the pieces are that it looks at and cuts.
        const float pieces = 0.6f * std::pow (0.1f, b.sharp) * perOctave;       // from 0.6 to 0.06 of an octave, to each side
        const int more = (int) std::max (0.5f, pieces * 0.35f) + 2, lo = std::max (0, p.first - more), hi = std::min (points, p.last + more);
        average (level.power, fine, std::max (0.5f, pieces * 0.5f), lo, hi);
        for (int i = lo; i < hi; ++i) fine[i] = quickDb (fine[i] + 1.0e-12f);
        const float margin = 3.5f - 3.0f * std::min (1.0f, drive), amount = 0.9f * std::min (1.0f, 0.35f + drive), most = std::abs (range), whole = most * smooth (drive * 4);
        for (int i = lo; i < hi; ++i)
        {
            const float over = fine[i] - level.around[i] - margin, soft = over <= -2 ? 0 : over >= 2 ? over : (over + 2) * (over + 2) * 0.125f;
            const float w = whole * (1 - quickExp (-soft * amount / most)); want[i] = fine[i] < -100 ? 0 : w;
        }
        average (want, want2, std::max (0.5f, pieces * 0.35f), p.first, p.last);
        bool any = false;
        for (int i = p.first; i < p.last; ++i)
        {
            const float to = (range < 0 ? -want2[i] : want2[i]) * p.share[i];
            p.cut[i] += (to - p.cut[i]) * (std::abs (to) > std::abs (p.cut[i]) ? up : down);
            if (std::abs (p.cut[i]) < 0.001f && std::abs (to) < 0.001f) p.cut[i] = 0;
            any = any || p.cut[i] != 0;
        }
        if (p.moved) { const bool before = p.letGo (0, p.first, down), after = p.letGo (p.last, points, down); p.moved = before || after; any = any || p.moved; }
        p.busy = any;
    }

    // Adds up what every band asks for and makes the two filters. Without a mid or side band they work on left and right.
    void build (const int (&channels)[bandCount], const float (&strength)[bandCount])
    {
        for (auto& c : lanes) { std::swap (c.now, c.next); std::swap (c.partNow, c.partNext); c.flatNow = c.flatNext; }
        for (auto& c : lanes) c.from = c.to;
        bool any = false; for (auto& p : parts) any = any || p.busy;
        bool same = true;
        for (int c = 0; c < 2; ++c)
        {
            auto& t = lanes[c].total; t.fill (0); if (! any) continue;
            for (int b = 0; b < bandCount; ++b)
                if (parts[b].busy && (channels[b] == stereo || channels[b] == (c == 0 ? mid : side)))
                    for (int i = 0; i < points; ++i) t[i] += parts[b].cut[i] * strength[b];
        }
        if (any) for (int b = 0; b < bandCount; ++b) if (parts[b].busy && channels[b] != stereo) same = false;
        for (int c = 0; c < 2; ++c)
        {
            auto& lane = lanes[c]; bool flat = true; Row high;
            for (int i = 0; i < points; ++i) { high[(size_t) i] = lane.total[(size_t) i] * (1 - lows[(size_t) i]); flat = flat && std::abs (high[(size_t) i]) < 0.0015f; }
            if (c == 1 && same) lane.to = lanes[0].to; else setBells (lane.total, lane.to);
            lane.flatNext = flat;
            if (flat) { std::fill (lane.next.begin(), lane.next.end(), 0.0f); lane.next[0] = 1; }
            else if (c == 1 && same) { lane.next = lanes[0].next; lane.partNext = lanes[0].partNext; }
            else { design (high, lane.next); for (int p = 0; p < 3; ++p) { float* d = lane.partNext.data() + p * (4 * hop + 4); std::copy_n (lane.next.data() + (p + 1) * hop, hop, d); std::fill (d + hop, d + 2 * hop, 0.0f); small.forward (d); } }
        }
        idle = true; for (auto& c : lanes) { idle = idle && c.flatNow && c.flatNext; for (int i = 0; i < bells; ++i) idle = idle && c.from[(size_t) i] == 0 && c.to[(size_t) i] == 0; }
    }

    // The bells, with gains that glide from one hop to the next. Four at a time: each works one sample behind the one before it.
    void ring (Lane& lane, float* x, int n, int at)
    {
        int list[bells + 4], count = 0;
        for (int b = 0; b < bells; ++b) { if (lane.from[(size_t) b] == 0 && lane.to[(size_t) b] == 0) lane.bellMemory[(size_t) b] = {}; else list[count++] = b; }
        const float each = 1 / (float) n; const V4 late { 1, 0, -1, -2 };
        for (int g = 0; g < count; g += 4)
        {
            V4 c[6], d[6], s1 {}, s2 {}, y {};
            for (int j = 0; j < 4; ++j)
            {
                Filter::Now p, q; 
                if (g + j < count) { const auto b = (size_t) list[g + j]; const float a = lane.from[b], z = lane.to[b]; p = bell[b].at (a + (z - a) * (float) at / (float) hop); q = bell[b].at (a + (z - a) * (float) (at + n) / (float) hop); s1[j] = lane.bellMemory[b].s1; s2[j] = lane.bellMemory[b].s2; }
                const float *f = &p.a1, *t = &q.a1; for (int k = 0; k < 6; ++k) { c[k][j] = f[k]; d[k][j] = t[k] - f[k]; }
            }
            for (int t = 0; t < n + 3; ++t)
            {
                const V4 in { t < n ? x[t] : 0, y[0], y[1], y[2] }, u = ((float) t + late) * each;
                const V4 a1 = c[0] + d[0] * u, a2 = c[1] + d[1] * u, a3 = c[2] + d[2] * u, m0 = c[3] + d[3] * u, m1 = c[4] + d[4] * u, m2 = c[5] + d[5] * u;
                const V4 v3 = in - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3, n1 = 2 * v1 - s1, n2 = 2 * v2 - s2;
                y = m0 * in + m1 * v1 + m2 * v2;
                if (t >= 3 && t < n) { s1 = n1; s2 = n2; }
                else for (int j = 0; j < 4; ++j) if (t >= j && t - j < n) { s1[j] = n1[j]; s2[j] = n2[j]; }
                if (t >= 3) x[t - 3] = y[3];
            }
            for (int j = 0; j < 4 && g + j < count; ++j) lane.bellMemory[(size_t) list[g + j]] = { s1[j], s2[j] };
        }
    }

    // Filters mid and side in place. at: how far into the current hop this starts.
    void process (float* m, float* s, int n, int at)
    {
        for (int c = 0; c < 2; ++c)
        {
            auto& lane = lanes[c]; float* x = c == 0 ? m : s;
            if (lane.write + n > (int) lane.past.size()) { std::copy (lane.past.begin() + (lane.write - taps), lane.past.begin() + lane.write, lane.past.begin()); lane.write = taps; }
            if (at == 0) { lane.newest = (lane.newest + 1) % 3; lane.fresh[lane.newest] = false; if (! (lane.flatNow && lane.flatNext)) tails (lane); }
            const float* now = lane.past.data() + lane.write; std::copy (x, x + n, lane.past.begin() + lane.write); lane.write += n;
            if (lane.flatNow && lane.flatNext) { ring (lane, x, n, at); continue; }
            if (n == 16)
            {
                float a[16] = {}, b[16] = {}; const float *p = lane.now.data(), *q = lane.next.data();
                for (int t = 0; t < hop; ++t) { const float j = p[t], k = q[t]; const float* from = now - t; for (int i = 0; i < 16; ++i) { a[i] += j * from[i]; b[i] += k * from[i]; } }
                std::copy_n (a, 16, mixOld.data()); std::copy_n (b, 16, mixNew.data());
            }
            else { run (lane.now, now, mixOld.data(), n); run (lane.next, now, mixNew.data(), n); }
            for (int i = 0; i < n; ++i) { const float u = ((float) (at + i) + 0.5f) / (float) hop; const float a = mixOld[(size_t) i] + lane.tailOld[(size_t) (at + i)], b = mixNew[(size_t) i] + lane.tailNew[(size_t) (at + i)]; x[i] = a + (b - a) * u; }
            ring (lane, x, n, at);
        }
    }

    bool idle = true;

private:
    using Row = std::array<float, points>;
    struct Level { Row power, around; };

    // Everything the filter still has to say about sound from before this hop: worked out in one go.
    void tails (Lane& lane)
    {
        const int width = 4 * hop + 4;
        for (int p = 0; p < 3; ++p)      // p: how many hops ago
        {
            const int at = (lane.newest + 3 - p) % 3; if (lane.fresh[at]) continue;
            float* d = lane.seenBlock[at].data(); std::copy_n (lane.past.data() + lane.write - (p + 2) * hop, 2 * hop, d); small.forward (d); lane.fresh[at] = true;
        }
        for (int k = 0; k < 2; ++k)
        {
            auto& to = k == 0 ? lane.tailOld : lane.tailNew; std::fill (to.begin(), to.end(), 0.0f); if (k == 0 ? lane.flatNow : lane.flatNext) continue;
            for (int p = 0; p < 3; ++p)
            {
                const float *__restrict x = lane.seenBlock[(lane.newest + 3 - p) % 3].data(), *__restrict h = (k == 0 ? lane.partNow : lane.partNext).data() + p * width; float* __restrict y = to.data();
                for (int i = 0; i <= hop; ++i) { y[2 * i] += x[2 * i] * h[2 * i] - x[2 * i + 1] * h[2 * i + 1]; y[2 * i + 1] += x[2 * i] * h[2 * i + 1] + x[2 * i + 1] * h[2 * i]; }
            }
            small.inverse (to.data()); std::copy_n (to.data() + hop, hop, to.data());
        }
    }

    void run (const std::vector<float>& h, const float* x, float* out, int n) const
    {
        constexpr int usual = 16;       // the length of nearly every call, spelled out so that it runs quickly
        if (n == usual)
        {
            float sum[usual] = {};
            for (int t = 0; t < hop; ++t) { const float k = h[(size_t) t]; const float* from = x - t; for (int i = 0; i < usual; ++i) sum[i] += k * from[i]; }
            std::copy (sum, sum + usual, out);
        }
        else for (int i = 0; i < n; ++i) { float sum = 0; for (int t = 0; t < hop; ++t) sum += h[(size_t) t] * x[i - t]; out[i] = sum; }
    }

    // The mean of everything within `reach` points to either side.
    static void average (const Row& in, Row& out, float reach, int lo = 0, int hi = points)
    {
        std::array<double, points + 1> sum; const int s0 = std::max (0, lo - (int) reach - 2), s1 = std::min (points, hi + (int) reach + 2); sum[(size_t) s0] = 0; for (int i = s0; i < s1; ++i) sum[(size_t) i + 1] = sum[(size_t) i] + in[(size_t) i];
        auto upTo = [&] (float x) { x = std::clamp (x, 0.0f, (float) points); const int i = std::min (points - 1, (int) x); return sum[(size_t) i] + (sum[(size_t) i + 1] - sum[(size_t) i]) * (x - (float) i); };
        for (int i = lo; i < hi; ++i) { const float a = std::max (0.0f, (float) i + 0.5f - reach), b = std::min ((float) points, (float) i + 0.5f + reach); out[(size_t) i] = (float) ((upTo (b) - upTo (a)) / (b - a)); }
    }

    const Level& levels (int source, int channel)
    {
        auto& level = found[source][channel]; if (seen[source][channel]) return level;
        seen[source][channel] = true;
        const float *a = spectrumA[source].data(), *b = spectrumB[source].data();
        sums[0] = 0;
        for (int k = 0; k <= size / 2; ++k)
        {
            const float ar = a[2 * k], ai = a[2 * k + 1], br = b[2 * k], bi = b[2 * k + 1]; float p;
            if (channel == stereo) p = 0.5f * (ar * ar + ai * ai + br * br + bi * bi);
            else { const float r = channel == mid ? ar + br : ar - br, i = channel == mid ? ai + bi : ai - bi; p = 0.25f * (r * r + i * i); }
            sums[(size_t) k + 1] = sums[(size_t) k] + p;
        }
        auto upTo = [&] (float x) { const int i = std::min (size / 2, (int) x); return sums[(size_t) i] + (sums[(size_t) i + 1] - sums[(size_t) i]) * (x - (float) i); };
        for (int i = 0; i < points; ++i) level.power[(size_t) i] = std::max (0.0f, (float) (upTo (high[i]) - upTo (low[i])) * weight[i] * 0.001f);
        const auto& deep = ears[source].power[channel]; for (int i = 0; i < lowPoints; ++i) level.power[(size_t) i] += (deep[(size_t) i] - level.power[(size_t) i]) * lows[(size_t) i];
        average (level.power, rough, perOctave / 12.0f); for (auto& v : rough) v = quickDb (v + 1.0e-12f);
        average (rough, level.around, perOctave * 0.75f);         // an octave and a half of neighbours
        return level;
    }

    void lookLong (int source)
    {
        auto& e = ears[source]; std::array<float, longSize / 2 + 1> parts[2][2];
        for (int c = 0; c < 2; ++c)
        {
            juce::FloatVectorOperations::multiply (longWork.data(), e.chain[c].ring.data() + e.write, longWindow.data(), longSize); std::fill (longWork.begin() + longSize, longWork.end(), 0.0f);
            longFft.forward (longWork.data()); for (int k = 0; k <= longSize / 2; ++k) { parts[c][0][(size_t) k] = longWork[(size_t) (2 * k)]; parts[c][1][(size_t) k] = longWork[(size_t) (2 * k + 1)]; }
        }
        for (int ch = 0; ch < 3; ++ch)
        {
            std::array<double, longSize / 2 + 2> sum; sum[0] = 0;
            for (size_t k = 0; k <= longSize / 2; ++k)
            {
                const float ar = parts[0][0][k], ai = parts[0][1][k], br = parts[1][0][k], bi = parts[1][1][k]; const float r = ch == mid ? ar + br : ar - br, i = ch == mid ? ai + bi : ai - bi;
                sum[k + 1] = sum[k] + (ch == stereo ? 0.5f * (ar * ar + ai * ai + br * br + bi * bi) : 0.25f * (r * r + i * i));
            }
            auto upTo = [&] (float x) { const int i = std::min (longSize / 2, (int) x); return sum[(size_t) i] + (sum[(size_t) i + 1] - sum[(size_t) i]) * (x - (float) i); };
            for (int i = 0; i < lowPoints; ++i) e.power[ch][(size_t) i] = std::max (0.0f, (float) (upTo (longHigh[i]) - upTo (longLow[i])) * longWeight[i] * 0.001f);
        }
    }

    // The bells overlap, so their gains are worked out together: the ones that come closest to the curve at and between them.
    static float bellHz (float i) { return 20.0f * std::exp2 (i / (float) perBell); }
    void makeBells()
    {
        constexpr int n = bells, places = 2 * bells; std::array<std::array<double, n>, places> shape; BandSettings b; b.width = bellWidth;
        for (int k = 0; k < n; ++k) { b.freq = bellHz ((float) k); bell[(size_t) k].tune (rate, b.freq, widthToQ (bellWidth, Kind::bell), Kind::bell); for (int p = 0; p < places; ++p) shape[(size_t) p][(size_t) k] = shapeDb (b, -6, bellHz ((float) p * 0.5f)) / -6; }
        std::array<std::array<double, n + places>, n> m {};
        for (size_t i = 0; i < n; ++i) { for (size_t j = 0; j < n; ++j) { for (size_t p = 0; p < places; ++p) m[i][j] += shape[p][i] * shape[p][j]; if (i == j) m[i][j] += 0.01; } for (size_t p = 0; p < places; ++p) m[i][n + p] = shape[p][i]; }
        for (size_t i = 0; i < n; ++i) { const double by = 1 / m[i][i]; for (auto& v : m[i]) v *= by; for (size_t j = 0; j < n; ++j) if (j != i) { const double f = m[j][i]; for (size_t k = 0; k < n + places; ++k) m[j][k] -= f * m[i][k]; } }
        for (size_t i = 0; i < n; ++i) for (size_t p = 0; p < places; ++p) solve[i][p] = (float) m[i][n + p];
    }
    void setBells (const Row& curve, std::array<float, bells>& gains) const
    {
        std::array<float, 2 * bells> want; bool any = false;
        for (int p = 0; p < 2 * bells; ++p) { const int i = p * perOctave / (2 * perBell); want[(size_t) p] = curve[(size_t) i] * lows[(size_t) i]; any = any || std::abs (want[(size_t) p]) > 0.0015f; }
        for (size_t i = 0; i < bells; ++i) { float g = 0; if (any) for (size_t p = 0; p < 2 * bells; ++p) g += solve[i][p] * want[p]; gains[i] = std::abs (g) < 0.001f ? 0 : g; }
    }

    // A minimum-phase filter with this curve, by way of its cepstrum.
    void design (const Row& curve, std::vector<float>& h)
    {
        std::fill (work.begin(), work.end(), 0.0f);
        for (int k = 0; k <= size / 2; ++k) { const float x = place[(size_t) k]; const int i = (int) x; work[(size_t) (2 * k)] = (curve[(size_t) i] + (curve[(size_t) i + 1] - curve[(size_t) i]) * (x - (float) i)) * 0.11512925f; }
        fft.inverse (work.data());
        for (int i = 1; i < size / 2; ++i) work[(size_t) i] *= 2;
        std::fill (work.begin() + size / 2 + 1, work.end(), 0.0f);
        fft.forward (work.data());
        for (int k = 0; k <= size / 2; ++k) { const float m = std::exp (work[(size_t) (2 * k)]), p = work[(size_t) (2 * k + 1)]; work[(size_t) (2 * k)] = m * std::cos (p); work[(size_t) (2 * k + 1)] = m * std::sin (p); }
        fft.inverse (work.data());
        juce::FloatVectorOperations::multiply (h.data(), work.data(), fadeOut.data(), taps);
    }

    static constexpr int longOrder = 10, longSize = 1 << longOrder, rising = longSize * 3 / 4, lowPoints = 5 * perOctave;       // up to 620 Hz
    static constexpr float bellWidth = 0.3f;
    struct Ears { struct { float s[8] = {}; std::vector<float> ring; } chain[2]; int write = 0, wait = 0, age = 0; std::array<float, points> power[3] {}; };
    Ears ears[2];
    struct { float k[4], a1[4], a2[4], a3[4]; } thin;
    int spacing = 8;
    Fft longFft;
    std::vector<float> longWork; std::array<float, longSize> longWindow {};
    float longLow[lowPoints], longHigh[lowPoints], longWeight[lowPoints];
    std::array<float, points> lows {};              // how much of each point the long picture and the bells do
    std::array<Filter, bells> bell; std::array<std::array<float, 2 * bells>, bells> solve {};
    double rate = 48000;
    Fft fft, small;
    std::vector<float> spectrumA[2], spectrumB[2], work, window, fadeOut, place, mixOld, mixNew;
    std::vector<double> sums;
    std::array<float, points> low, high, weight;
    Level found[2][3]; bool seen[2][3] = {};
    Row fine, rough, want, want2;
};
