#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <ctime>
#include <vector>

// How fast one core of this computer does the kinds of work plug-ins are made of. Each part gives how many
// million samples (or points) it gets through in a second of CPU time. More is faster.
namespace Speed
{
inline double now() { timespec t; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return (double) t.tv_sec + 1e-9 * (double) t.tv_nsec; }
inline volatile float sink;          // so none of the work can be left out

// Best of a few short tries, since anything else going on only ever makes one slower.
template <typename Work> double best (double millions, Work work)
{
    double t = 1e9; for (int i = 0; i < 7; ++i) { const double a = now(); work(); t = std::min (t, now() - a); } return millions / t;
}

inline std::array<double, 4> parts()
{
    constexpr int n = 1 << 16; std::vector<float> x (n), y (n); unsigned r = 1; for (auto& v : x) { r = r * 1664525u + 1013904223u; v = (float) (int) r * 4e-10f; }
    std::array<double, 4> out {};
    out[0] = best (n * 12 / 1e6, [&]          // filters: twelve in a row, each waiting for its last answer
    {
        double z1[12] {}, z2[12] {};
        for (int i = 0; i < n; ++i) { double v = x[(size_t) i]; for (int k = 0; k < 12; ++k) { const double o = 0.2 * v + z1[k]; z1[k] = 0.39 * v + 0.37 * o + z2[k]; z2[k] = 0.2 * v - 0.19 * o; v = o * 1.02; } y[(size_t) i] = (float) v; }
        sink = y[77];
    });
    out[1] = best (n / 1e6, [&]              // curves: the math behind saturation and compressors
    {
        float env = 0; for (int i = 0; i < n; ++i) { const float v = x[(size_t) i]; env += 0.01f * (std::abs (v) - env); y[(size_t) i] = std::tanh (3 * v) * std::exp (-env) + std::log (1.0f + env); } sink = y[78];
    });
    std::vector<float> line (1 << 19);
    out[2] = best (n * 8 / 1e6, [&]          // echoes: eight long delay lines read and written all over two megabytes
    {
        constexpr int size = 1 << 16; float d[8] {}; static constexpr int at[8] { 7919, 11003, 16411, 21001, 27191, 34501, 41617, 52361 };
        for (int i = 0; i < n; ++i)
        {
            float sum = 0; for (int k = 0; k < 8; ++k) { const auto p = (size_t) (k * size + ((i - at[k] + size) & (size - 1))); const float a = line[p], b = line[(size_t) (k * size + ((i - at[k] + size + 1) & (size - 1)))]; d[k] += 0.4f * (0.7f * a + 0.3f * b - d[k]); sum += d[k]; }
            sum *= 0.25f; for (int k = 0; k < 8; ++k) line[(size_t) (k * size + (i & (size - 1)))] = x[(size_t) i] + 0.7f * (d[k] - sum); y[(size_t) i] = sum;
        }
        sink = y[79];
    });
    constexpr int f = 2048; std::vector<std::complex<float>> a (f), turn (f / 2); for (int i = 0; i < f / 2; ++i) turn[(size_t) i] = std::polar (1.0f, -6.2831853f * (float) i / f);
    out[3] = best (f * 16 / 1e6, [&]         // spectra: a plain FFT
    {
        for (int rep = 0; rep < 16; ++rep)
        {
            for (int i = 0; i < f; ++i) a[(size_t) i] = x[(size_t) (i + rep * f)];
            for (int size = f; size > 1; size /= 2)
                for (int s = 0; s < f; s += size)
                    for (int i = 0; i < size / 2; ++i) { auto& p = a[(size_t) (s + i)]; auto& q = a[(size_t) (s + i + size / 2)]; const auto w = turn[(size_t) (i * (f / size))]; const float re = p.real() - q.real(), im = p.imag() - q.imag(); p += q; q = { re * w.real() - im * w.imag(), re * w.imag() + im * w.real() }; }
        }
        sink = a[5].real();
    });
    return out;
}
}
