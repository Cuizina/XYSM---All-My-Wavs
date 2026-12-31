#pragma once
#include <juce_dsp/juce_dsp.h>
// Real transforms of 2^order samples. A Mac has a very fast one of its own, which JUCE uses. JUCE's own, for everywhere
// else, isn't, so there the work is done here by one complex transform of half the length.
struct Fft
{
#if JUCE_MAC
    std::unique_ptr<juce::dsp::FFT> f;
    void prepare (int order) { f = std::make_unique<juce::dsp::FFT> (order); }
    void forward (float* d) { f->performRealOnlyForwardTransform (d, true); }
    void inverse (float* d) { f->performRealOnlyInverseTransform (d); }
#else
    int n = 0, h = 0; std::vector<float> a, b, c, d, tw, cr, ci;
    void prepare (int order)
    {
        n = 1 << order; h = n / 2; for (auto* v : { &a, &b, &c, &d }) v->assign ((size_t) h, 0.0f);
        tw.clear(); for (int m = h; m >= 4; m /= 4) for (int p = 0; p < m / 4; ++p) for (int k = 1; k < 4; ++k) { const double t = -6.283185307179586 * p * k / m; tw.push_back ((float) std::cos (t)); tw.push_back ((float) std::sin (t)); }
        cr.resize ((size_t) h + 1); ci = cr; for (int k = 0; k <= h; ++k) { const double t = -6.283185307179586 * k / n; cr[(size_t) k] = (float) std::cos (t); ci[(size_t) k] = (float) std::sin (t); }
    }
    static void four (const float* __restrict xr, const float* __restrict xi, float* __restrict yr, float* __restrict yi, const float* w, int m, int s)
    {
        for (int p = 0; p < m; ++p, w += 6)
        {
            const float w1r = w[0], w1i = w[1], w2r = w[2], w2i = w[3], w3r = w[4], w3i = w[5]; const int i0 = s * p, i1 = i0 + s * m, i2 = i1 + s * m, i3 = i2 + s * m, o = 4 * s * p;
            for (int q = 0; q < s; ++q)
            {
                const float ar = xr[i0 + q], ai = xi[i0 + q], br = xr[i1 + q], bi = xi[i1 + q], kr = xr[i2 + q], ki = xi[i2 + q], dr = xr[i3 + q], di = xi[i3 + q];
                const float sr = ar + kr, si = ai + ki, tr = ar - kr, ti = ai - ki, ur = br + dr, ui = bi + di, vr = bi - di, vi = dr - br;   // v = -j (b - d)
                yr[o + q] = sr + ur; yi[o + q] = si + ui;
                const float er = tr + vr, ei = ti + vi, fr = sr - ur, fi = si - ui, gr = tr - vr, gi = ti - vi;
                yr[o + s + q] = er * w1r - ei * w1i; yi[o + s + q] = er * w1i + ei * w1r; yr[o + 2 * s + q] = fr * w2r - fi * w2i; yi[o + 2 * s + q] = fr * w2i + fi * w2r; yr[o + 3 * s + q] = gr * w3r - gi * w3i; yi[o + 3 * s + q] = gr * w3i + gi * w3r;
            }
        }
    }
    void half (float*& r, float*& i)     // from a, b
    {
        float *xr = a.data(), *xi = b.data(), *yr = c.data(), *yi = d.data(); const float* w = tw.data(); int s = 1, m = h;
        for (; m >= 4; m /= 4, s *= 4) { four (xr, xi, yr, yi, w, m / 4, s); w += 6 * (m / 4); std::swap (xr, yr); std::swap (xi, yi); }
        if (m == 2) { for (int q = 0; q < s; ++q) { const float ar = xr[q], ai = xi[q], br = xr[q + s], bi = xi[q + s]; yr[q] = ar + br; yi[q] = ai + bi; yr[q + s] = ar - br; yi[q + s] = ai - bi; } std::swap (xr, yr); std::swap (xi, yi); }
        r = xr; i = xi;
    }
    void forward (float* x)
    {
        for (int k = 0; k < h; ++k) { a[(size_t) k] = x[2 * k]; b[(size_t) k] = x[2 * k + 1]; }
        float *r, *i; half (r, i);
        x[0] = r[0] + i[0]; x[1] = 0; x[n] = r[0] - i[0]; x[n + 1] = 0;
        for (int k = 1; k <= h / 2; ++k)
        {
            const int l = h - k; const float er = 0.5f * (r[k] + r[l]), ei = 0.5f * (i[k] - i[l]), or_ = 0.5f * (i[k] + i[l]), oi = 0.5f * (r[l] - r[k]), wr = cr[(size_t) k], wi = ci[(size_t) k];
            const float tr = or_ * wr - oi * wi, ti = or_ * wi + oi * wr; x[2 * k] = er + tr; x[2 * k + 1] = ei + ti; x[2 * l] = er - tr; x[2 * l + 1] = ti - ei;
        }
    }
    void inverse (float* x)
    {
        const float g = 1.0f / (float) h;       // swaps real and imaginary to run the same transform backwards
        for (int k = 0; k < h; ++k)
        {
            const int l = h - k; const float xr = x[2 * k], xi = x[2 * k + 1], yr = x[2 * l], yi = -x[2 * l + 1], er = 0.5f * (xr + yr), ei = 0.5f * (xi + yi), dr = 0.5f * (xr - yr), di = 0.5f * (xi - yi), wr = cr[(size_t) k], wi = -ci[(size_t) k];
            const float or_ = dr * wr - di * wi, oi = dr * wi + di * wr; b[(size_t) k] = (er - oi) * g; a[(size_t) k] = (ei + or_) * g;
        }
        float *r, *i; half (r, i); for (int k = 0; k < h; ++k) { x[2 * k] = i[k]; x[2 * k + 1] = r[k]; }
    }
#endif
};
