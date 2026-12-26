#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Inflate.h"
#include "Clip.h"
#include "Limit.h"
#include "Loudness.h"

struct Settings
{
    float inflate = 0, inflateStyle = 0.5f, clipGain = 0, clipCeiling = 0, clipStyle = 0.7f,
          limitGain = 0, limitCeiling = -1, limitStyle = 0.5f;
    bool inflateOn = true, clipOn = true, limitOn = true, clipFirst = false, bypass = false, difference = false;
    float input = 0;
    bool protect = false;
    float output = 0;
};

// One sliver of the picture: the highest level at each point along the way.
struct Column
{
    float stage[4] = {};            // coming in, after the first, second and third panel
    float beforeClip = 0, beforeLimit = 0, reduction = 1;
    bool clipFirst = false;
};

// The whole path: input gain > (Inflate, Clip in either order, oversampled) > Limit > output
// gain (down only) > meters.
// Limit is three steps: gain that rides the peaks, a shave of what is still over the ceiling
// (oversampled), and a guard for the little that grows back when that is brought back down.
// All three work on left and right apart.
class Engine
{
public:
    static constexpr double columnsPerSecond = 40.0;

    void prepare (double sampleRate, int maxBlock, int channelCount)
    {
        rate = sampleRate; channels = channelCount;
        const int stages = rate < 60000 ? 3 : rate < 120000 ? 2 : 1;        // about 384 kHz inside
        for (auto* o : { &over, &overLimit })
        {
            *o = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) channels, (size_t) stages,
                    juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
            (*o)->initProcessing ((size_t) maxBlock);
        }
        factor = 1 << stages;
        overDelay = (int) std::lround (over->getLatencyInSamples());
        for (auto& s : shapers) s.prepare (rate * factor);
        for (auto& l : limit) l.prepare (rate, 0.003, false);
        for (auto& g : guard) g.prepare (rate, 0.001, true);
        for (auto& o : overs) o.prepare (rate, 0.03);
        for (auto& e : edge) e.prepare (rate, 0.00015);
        clipGained.prepare (rate); limitGained.prepare (rate);
        lineSize = 1; while (lineSize < afterRide() + maxBlock + 1) lineSize *= 2;
        ridden.setSize (channels, lineSize); going.assign ((size_t) lineSize, 0.0f); held.assign ((size_t) lineSize, 1.0f);
        roofs.assign ((size_t) maxBlock, 0.0f); for (auto& e : edges) e.assign ((size_t) maxBlock, 0.0f);
        delaySize = 1; while (delaySize < getLatency() + maxBlock + 1) delaySize *= 2;
        dry.setSize (channels, delaySize);
        tapA.setSize (1, maxBlock); tapB.setSize (1, maxBlock); tapC.setSize (1, maxBlock); tapD.setSize (1, maxBlock);
        inMeter.prepare (rate); outMeter.prepare (rate);
        match.prepare (rate, 0.25); bypassMix.prepare (rate); input.prepare (rate); output.prepare (rate); differenceMix.prepare (rate);
        columnLength = std::max (1, (int) std::lround (rate / columnsPerSecond));
        reset();
    }

    void set (const Settings& s) { now = s; push(); }

    void reset()
    {
        push();
        active = now.clipFirst ? 1 : 0; fade = 0;
        over->reset(); overLimit->reset(); for (auto& s : shapers) s.reset();
        ridden.clear(); std::fill (going.begin(), going.end(), 0.0f); std::fill (held.begin(), held.end(), 1.0f); lineAt = 0;
        for (auto& l : limit) l.reset();
        for (auto& g : guard) g.reset();
        for (auto& o : overs) o.reset();
        for (auto& e : edge) { e.target = 0; e.snap(); }
        clipGained.reset(); limitGained.reset(); dry.clear(); dryAt = 0; inMeter.reset(); outMeter.reset(); peakSeen = 0;
        match.target = 1; match.snap(); bypassMix.snap(); input.snap(); output.snap(); differenceMix.snap(); column = {}; columnAt = 0;
    }

    int getLatency() const { return overDelay + limit[0].latency() + afterRide(); }

    template <typename Emit>
    void process (float* const* data, int n, Emit&& emit)
    {
        const int mask = delaySize - 1;
        for (int i = 0; i < n; ++i)
        {
            const float g = input.next();
            for (int c = 0; c < channels; ++c) { data[c][i] *= g; dry.setSample (c, (dryAt + i) & mask, data[c][i]); }
        }

        juce::dsp::AudioBlock<float> block (data, (size_t) channels, (size_t) n);
        auto up = over->processSamplesUp (block);
        float* os[2] = { up.getChannelPointer (0), channels > 1 ? up.getChannelPointer (1) : nullptr };
        shape (os, n);
        // Only the change comes back down, on top of the sound as it was. So whatever is left alone
        // stays exactly as it came in, highs included.
        over->processSamplesDown (block);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i) data[c][i] += dry.getSample (c, (dryAt + i - overDelay) & mask);

        shave (data, n);

        for (int i = 0; i < n; ++i)
        {
            float x[2] = {}, plain[2] = {}, last = 1, before = 0, roof = 0;
            for (int c = 0; c < channels; ++c)
            {
                x[c] = data[c][i];
                plain[c] = dry.getSample (c, (dryAt + i - getLatency()) & mask);
            }
            for (int c = 0; c < channels; ++c) last = std::min (last, guard[c].process (x[c], before, roof));
            const size_t then = (size_t) ((lineAt + i - afterRide()) & (lineSize - 1));

            // Both meters hear the output gain, so the loudness match between them doesn't move with it.
            const float o = output.next(), plainOut[2] = { plain[0] * o, plain[1] * o }, out[2] = { x[0] * o, x[1] * o };
            inMeter.add (plainOut, channels); outMeter.add (out, channels);
            const float m = match.next(), b = bypassMix.next(), d = differenceMix.next();
            float loudest = 0;
            for (int c = 0; c < channels; ++c)
            {
                loudest = std::max (loudest, std::abs (x[c]));
                const float same = plain[c] * m;
                float y = x[c] + d * (x[c] - same - x[c]);
                y += b * (same - y);
                data[c][i] = y * o;
            }
            peakSeen = std::max (peakSeen, loudest * o);
            limitGained.out (x, channels, loudest);

            auto keep = [] (float& a, float v) { a = std::max (a, v); };
            keep (column.stage[0], tapA.getSample (0, i)); keep (column.stage[1], tapB.getSample (0, i));
            keep (column.beforeClip, tapC.getSample (0, i)); keep (column.stage[2], tapD.getSample (0, i));
            keep (column.beforeLimit, going[then]); keep (column.stage[3], loudest);
            column.reduction = std::min (column.reduction, held[then] * last);
            if (++columnAt >= columnLength) { column.clipFirst = active == 1; emit (column); column = {}; columnAt = 0; }
        }
        dryAt = (dryAt + n) & mask; lineAt = (lineAt + n) & (lineSize - 1);

        // Same loudness for the untouched sound, from the last three seconds of both.
        if (inMeter.shortEnergy > 1.0e-7 && outMeter.shortEnergy > 1.0e-7)
            match.target = (float) std::sqrt (juce::jlimit (0.001, 100.0, outMeter.shortEnergy / inMeter.shortEnergy));
    }

    // How many dB louder Clip and Limit let the song be without higher peaks.
    float gained() const { return (now.clipOn ? clipGained.db : 0.0f) + (now.limitOn ? limitGained.db : 0.0f); }

    Loudness inMeter, outMeter;
    Gained clipGained, limitGained;
    float peakSeen = 0;

private:
    struct Shaper
    {
        void prepare (double r) { inflate.prepare (r); clip.prepare (r); }
        void reset() { inflate.reset(); clip.reset(); }
        Inflate inflate; Clip clip;
    };

    static float top (const float* x, int ch) { return ch > 1 ? std::max (std::abs (x[0]), std::abs (x[1])) : std::abs (x[0]); }

    // What Clip was given and what it made of it: the first of each lump of samples, and its peak.
    struct Seen { float in[2] = {}, out[2] = {}, topIn = 0, topOut = 0; bool taken = false; };

    void run (int which, float* x, float& middle, float& beforeClip, Seen* seen)
    {
        auto& s = shapers[which]; float pre[2] = {};
        auto clip = [&]
        {
            const float in[2] = { x[0], x[1] };
            s.clip.process (x, channels, pre);
            if (seen == nullptr) return;
            if (! seen->taken) { seen->taken = true; for (int c = 0; c < 2; ++c) { seen->in[c] = in[c]; seen->out[c] = x[c]; } }
            seen->topIn = std::max (seen->topIn, top (in, channels)); seen->topOut = std::max (seen->topOut, top (x, channels));
        };
        if (which == 0) { s.inflate.process (x, channels); middle = top (x, channels); clip(); }
        else            { clip(); middle = top (x, channels); s.inflate.process (x, channels); }
        beforeClip = top (pre, channels);
    }

    void shape (float* const* os, int n)
    {
        const int wanted = now.clipFirst ? 1 : 0;
        if (wanted != active && fade <= 0)      // swap: both orders run for a moment and cross over
        {
            shapers[wanted] = shapers[active];
            active = wanted; fade = 1;
        }
        const float step = 1.0f / (0.02f * (float) (rate * factor));
        for (int i = 0; i < n; ++i)
        {
            float a = 0, b = 0, p = 0, d = 0; Seen seen;
            for (int k = 0; k < factor; ++k)
            {
                const int j = i * factor + k;
                float x[2] = { os[0][j], channels > 1 ? os[1][j] : 0.0f }, mid = 0, pre = 0;
                const float was[2] = { x[0], x[1] };
                a = std::max (a, top (x, channels));
                if (fade > 0)
                {
                    float old[2] = { x[0], x[1] }, u1, u2;
                    run (1 - active, old, u1, u2, nullptr); run (active, x, mid, pre, &seen);
                    for (int c = 0; c < channels; ++c) x[c] += fade * (old[c] - x[c]);
                    fade -= step;
                }
                else run (active, x, mid, pre, &seen);
                b = std::max (b, mid); p = std::max (p, pre); d = std::max (d, top (x, channels));
                for (int c = 0; c < channels; ++c) os[c][j] = x[c] - was[c];
            }
            clipGained.in (seen.in, channels, seen.topIn); clipGained.out (seen.out, channels, seen.topOut);
            tapA.setSample (0, i, a); tapB.setSample (0, i, b); tapC.setSample (0, i, p); tapD.setSample (0, i, d);
        }
    }

    int afterRide() const { return overDelay + guard[0].latency(); }

    // Limit's gain, then the tops it left, cut off at the ceiling. As above, only the change is resampled.
    // The cut starts bending a little under the ceiling, the more there is to cut, so it has no hard
    // corner. That fades in just before the peak arrives, and with nothing to cut nothing is touched.
    void shave (float* const* data, int n)
    {
        const int mask = lineSize - 1;
        for (int i = 0; i < n; ++i)
        {
            const size_t at = (size_t) ((lineAt + i) & mask);
            float x[2] = {}, before[2] = {}, roof = 0;
            for (int c = 0; c < channels; ++c) x[c] = data[c][i];
            limitGained.in (x, channels, top (x, channels));
            held[at] = 1;
            for (int c = 0; c < channels; ++c)
            {
                held[at] = std::min (held[at], limit[c].process (x[c], before[c], roof));
                const float over = overs[c].next (std::abs (x[c]) / roof) - 1.0f;
                edge[c].target = juce::jlimit (0.0f, 0.3f, over);
                edges[c][(size_t) i] = edge[c].next();
                data[c][i] = x[c]; ridden.setSample (c, (int) at, x[c]);
            }
            roofs[(size_t) i] = roof;
            going[at] = top (before, channels);
        }
        juce::dsp::AudioBlock<float> block (data, (size_t) channels, (size_t) n);
        auto up = overLimit->processSamplesUp (block);
        for (int i = 0; i < n; ++i)
        {
            const float roof = roofs[(size_t) i]; float most = roof;
            for (int c = 0; c < channels; ++c)
            {
                float* x = up.getChannelPointer ((size_t) c) + i * factor;
                const float knee = std::min (0.9999f, 1.0f - edges[c][(size_t) i]);
                for (int k = 0; k < factor; ++k) { most = std::max (most, std::abs (x[k])); x[k] = roof * Clip::shape (x[k] / roof, knee) - x[k]; }
            }
            held[(size_t) ((lineAt + i) & mask)] *= roof / most;
        }
        overLimit->processSamplesDown (block);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i) data[c][i] += ridden.getSample (c, (lineAt + i - overDelay) & mask);
    }

    void push()
    {
        for (auto& s : shapers)
        {
            s.inflate.amount.target = now.inflateOn ? now.inflate : 0.0f; s.inflate.style.target = now.inflateStyle;
            s.clip.gain.target = dbToGain (now.clipGain); s.clip.ceiling.target = dbToGain (now.clipCeiling);
            s.clip.protect = now.protect; s.clip.hard.target = now.clipStyle; s.clip.on.target = now.clipOn ? 1.0f : 0.0f;
        }
        // Clipped peaks grow back a little once the ultrasonics are filtered out. Limit deals with
        // that. With Limit off, its guard still trims just that regrowth to Clip's ceiling, because
        // cutting it off here would bring back the aliasing that the oversampling removed.
        const bool trim = now.clipOn && ! now.limitOn && ! now.clipFirst;
        for (auto& l : limit)
        {
            l.gain.target = dbToGain (now.limitGain); l.punch.target = now.limitStyle; l.on.target = now.limitOn ? 1.0f : 0.0f;
            l.ceiling.target = dbToGain (now.limitCeiling);
        }
        for (auto& g : guard)
        {
            g.gain.target = g.punch.target = 1.0f; g.on.target = now.limitOn || trim ? 1.0f : 0.0f;
            g.ceiling.target = dbToGain (trim ? now.clipCeiling : now.limitCeiling);
        }
        input.target = dbToGain (now.input); output.target = dbToGain (now.output);
        bypassMix.target = now.bypass ? 1.0f : 0.0f; differenceMix.target = now.difference ? 1.0f : 0.0f;
    }

    Settings now;
    double rate = 48000;
    int channels = 2, factor = 8, overDelay = 0, delaySize = 1, dryAt = 0, active = 0, columnLength = 256, columnAt = 0;
    float fade = 0;
    std::unique_ptr<juce::dsp::Oversampling<float>> over, overLimit;
    Shaper shapers[2];              // 0: Inflate then Clip. 1: Clip then Inflate.
    Limit limit[2], guard[2];       // left and right
    Peak overs[2];
    Glide edge[2];
    int lineSize = 1, lineAt = 0;
    juce::AudioBuffer<float> ridden;
    std::vector<float> going, held, roofs, edges[2];
    juce::AudioBuffer<float> dry, tapA, tapB, tapC, tapD;
    Glide input, output, match, bypassMix, differenceMix;
    Column column;
};
