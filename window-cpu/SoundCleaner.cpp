#include <juce_dsp/juce_dsp.h>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <array>
#include <vector>
#include <atomic>
namespace A {
#include OLD
}
namespace B {
#include NEW
}
static juce::Random r (9);
template <class S> void band (S& s, int i, const float* v) { auto& b = s.bands[i]; b.used = v[0] > .3f; b.freq = 25 * std::pow (700.f, v[1]); b.kind = (int) (v[2] * 2.99f); b.range = -14 + 20 * v[3]; b.width = .3f + 3 * v[4]; b.mode = v[5] > .3f; b.sharp = v[6]; b.channel = v[7] < .5f ? 0 : v[7] < .75f ? 1 : 2; b.sidechain = v[8] > .85f; }
int main (int, char** argv)
{
    juce::ScopedNoDenormals nd; const double rate = atof (argv[1]); const int block = atoi (argv[2]), trials = atoi (argv[3]); const int n = (int) rate * 6; double worst = -300, all[2] = {};
    for (int t = 0; t < trials; ++t)
    {
        std::vector<float> x[2]; float lp = 0; for (auto& c : x) c.resize ((size_t) n);
        for (int i = 0; i < n; ++i) { const double s = i / rate, k = std::fmod (s, .5); for (int c = 0; c < 2; ++c) { const float z = r.nextFloat() * 2 - 1; lp += (z - lp) * .3f; x[c][(size_t) i] = (s > 3 && s < 3.4 ? 0 : .8f) * (float) (.5 * std::exp (-k * 8) * std::sin (6.2832 * 50 * k) + .15 * std::sin (6.2832 * 440 * s) + .12 * std::sin (6.2832 * 3111 * s + c) + .08 * std::sin (6.2832 * 311 * s) + .3 * std::exp (-k * 20) * (z - lp) + .05 * lp); } }
        float v[6][9]; for (auto& b : v) for (auto& f : b) f = r.nextFloat();
        A::Settings sa; B::Settings sb; auto put = [&] { for (int i = 0; i < 6; ++i) { band (sa, i, v[i]); band (sb, i, v[i]); } }; put();
        auto a = std::make_unique<A::Engine>(); auto b = std::make_unique<B::Engine>(); a->set (sa); b->set (sb); a->prepare (rate); b->prepare (rate); auto y0 = x[0], y1 = x[1], z0 = x[0], z1 = x[1]; int next = (int) rate; std::vector<std::string> log; double w[2] = {}, e = 0;
        for (int at = 0; at < n; at += block)
        {
            const int m = std::min (block, n - at); if (at >= next) { next += (int) (rate * .7); const float f0 = r.nextFloat(); const int p = r.nextInt (6), q = r.nextInt (9); v[p][q] = f0; put(); log.push_back (std::to_string (at / rate) + " band " + std::to_string (p) + " field " + std::to_string (q) + " used " + std::to_string (sa.bands[p].used) + " ch " + std::to_string (sa.bands[p].channel) + " mode " + std::to_string (sa.bands[p].mode)); } a->set (sa); b->set (sb);
            const float *ol = x[1].data() + at, *orr = x[0].data() + at;
            auto t0 = juce::Time::getHighResolutionTicks(); a->process (&y0[(size_t) at], &y1[(size_t) at], m, ol, orr); auto t1 = juce::Time::getHighResolutionTicks(); b->process (&z0[(size_t) at], &z1[(size_t) at], m, ol, orr); auto t2 = juce::Time::getHighResolutionTicks(); w[0] += (double) (t1 - t0); w[1] += (double) (t2 - t1);
        }
        for (int i = 0; i < n; ++i) e = std::max (e, (double) std::max (std::abs (y0[(size_t) i] - z0[(size_t) i]), std::abs (y1[(size_t) i] - z1[(size_t) i])));
        const double db = 20 * std::log10 (e + 1e-15); worst = std::max (worst, db); if (db > -95) { std::cout << "trial " << t << " " << db << " dBFS\n"; int from = -1, last = -1; for (int i = 0; i < n; ++i) if (std::max (std::abs (y0[(size_t) i] - z0[(size_t) i]), std::abs (y1[(size_t) i] - z1[(size_t) i])) > 1e-5) { if (from < 0) from = i; last = i; } std::cout << "  from " << from / rate << " to " << last / rate << " s\n"; for (auto& q : log) std::cout << "  " << q << "\n"; } const double per = 100 / (juce::Time::getHighResolutionTicksPerSecond() * 6.0) / trials; all[0] += w[0] * per; all[1] += w[1] * per;
    }
    std::cout << rate << " block " << block << ", " << trials << " random songs: worst sample " << worst << " dBFS, CPU " << all[0] << "% to " << all[1] << "%" << std::endl;
}
