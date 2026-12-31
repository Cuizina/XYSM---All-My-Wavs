#include <juce_dsp/juce_dsp.h>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <array>
#include <vector>
namespace A {
#include OLD
}
namespace B {
#include NEW
}
static juce::Random r (5);
template <class S> S from (const float* v, int os) { S s; s.inflateOn = v[0] > .5f; s.clipOn = v[1] > .5f; s.limitOn = v[2] > .5f; s.inflate = v[3]; s.inflateStyle = v[4]; s.clipGain = v[5]; s.clipCeiling = v[6]; s.clipStyle = v[7]; s.limitGain = v[8]; s.limitCeiling = v[9]; s.limitStyle = v[10]; s.clipFirst = v[11] > .5f; s.protect = v[12] > .5f; s.input = v[13]; if constexpr (requires { s.oversampling; }) s.oversampling = os; return s; }
int main (int argc, char** argv)
{
    const double rate = atof (argv[1]); const int os = atoi (argv[2]), block = atoi (argv[3]); const int trials = atoi (argv[4]);
    const int n = (int) rate * 6; double worst = -300;
    for (int t = 0; t < trials; ++t)
    {
        // music with loud, quiet and silent parts
        juce::AudioBuffer<float> x (2, n); float lp = 0; for (int i = 0; i < n; ++i) { const double s = i / rate, k = std::fmod (s, .5); const float level = s < 1.5 ? 1.f : s < 3 ? .1f : s < 3.5 ? 0.f : s < 4.5 ? .5f : 1.f;
            for (int c = 0; c < 2; ++c) { const float z = r.nextFloat() * 2 - 1; lp += (z - lp) * .3f; x.setSample (c, i, level * (float) (.6 * std::exp (-k * 8) * std::sin (6.2832 * 50 * k) + .2 * std::sin (6.2832 * 440 * s) + .12 * std::sin (6.2832 * 3111 * s + c) + .3 * std::exp (-k * 40) * (z - lp))); } }
        auto pick = [&] (float* v) { for (int i = 0; i < 3; ++i) v[i] = r.nextFloat() < .6f; v[3] = r.nextFloat() < .4f ? 0 : r.nextFloat(); v[4] = r.nextFloat(); v[5] = r.nextFloat() < .5f ? 0 : 12 * r.nextFloat(); v[6] = r.nextFloat() < .5f ? 0 : -8 * r.nextFloat(); v[7] = r.nextFloat(); v[8] = r.nextFloat() < .4f ? 0 : 12 * r.nextFloat(); v[9] = -6 * r.nextFloat(); v[10] = r.nextFloat(); v[11] = r.nextBool(); v[12] = r.nextFloat() < .3f; v[13] = r.nextFloat() < .5f ? 0 : r.nextFloat() * 12 - 8; };
        float v[14]; pick (v); if (argc > 5) { const float d[] = { 1, 1, 1, 0, .5f, 0, 0, .7f, 0, -1, .5f, 0, 0, 0 }; std::copy (d, d + 14, v); if (argv[5][0] == 'o') v[0] = v[1] = v[2] = 0; if (argv[5][0] == 'p') { v[3] = .5f; v[5] = 5; v[8] = 5; } }
        auto a = std::make_unique<A::Engine>(); auto b = std::make_unique<B::Engine>(); a->set (from<A::Settings> (v, 2)); b->set (from<B::Settings> (v, os)); a->prepare (rate, block, 2); b->prepare (rate, block, 2);
        auto y = x, z = x; double ta = 0, tb = 0; int next = argc > 5 ? n * 2 : (int) (rate * 1.1);
        for (int at = 0; at < n; at += block)
        {
            const int m = std::min (block, n - at); if (at >= next) { next += (int) (rate * .9); float w[14]; pick (w); v[r.nextInt (14)] = w[r.nextInt (1)]; const int j = r.nextInt (14); v[j] = w[j]; v[0] = w[0]; for (int i = 0; i < 3; ++i) v[i] = v[i] > .5f; }
            v[3] = juce::jlimit (0.f, 1.f, v[3]); a->set (from<A::Settings> (v, 2)); b->set (from<B::Settings> (v, os)); float* p[2] = { y.getWritePointer (0, at), y.getWritePointer (1, at) }; float* q[2] = { z.getWritePointer (0, at), z.getWritePointer (1, at) };
            auto t0 = juce::Time::getHighResolutionTicks(); a->process (p, m, [] (auto&) {}); auto t1 = juce::Time::getHighResolutionTicks(); b->process (q, m, [] (auto&) {}); auto t2 = juce::Time::getHighResolutionTicks(); ta += (double) (t1 - t0); tb += (double) (t2 - t1);
        }
        const int la = a->getLatency(), lb = b->getLatency(); double e = 0, big = 0, sq = 0, ss = 0; int where = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i + std::max (la, lb) < n; ++i) { const double u = y.getSample (c, i + la), d = u - z.getSample (c, i + lb); if (std::abs (d) > e) { e = std::abs (d); where = i; } big = std::max (big, std::abs (u)); sq += d * d; ss += u * u; }
        const double db = 20 * std::log10 (e / big + 1e-15); worst = std::max (worst, db); const double per = 100 / (juce::Time::getHighResolutionTicksPerSecond() * 6.0);
        if (trials < 5 || db > -90) std::cout << "trial " << t << ": largest difference " << juce::String (db, 1) << " dB at " << juce::String (where / rate, 3) << " s, average " << juce::String (10 * std::log10 (sq / (ss + 1e-20) + 1e-15), 1) << " dB; CPU old " << juce::String (ta * per, 2) << "% new " << juce::String (tb * per, 2) << "%; latency " << la << " " << lb << std::endl;
    }
    std::cout << rate << " os " << os << " block " << block << " worst " << worst << std::endl;
}
