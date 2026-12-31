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
    bool inflateOn = true, clipOn = true, limitOn = true, clipFirst = false, difference = false;
    float input = 0;
    bool protect = false;
    float output = 0;
    int oversampling = 0;           // Off, 4x, 8x, 16x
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
//
// Oversampling is a choice, and Off runs all of it at the song's own rate. With it on, each of the two
// oversamplers rests while there is nothing for it to do, and is brought up to date before it is needed.
class Engine
{
public:
    static constexpr double columnsPerSecond = 160.0;

    void prepare (double sampleRate, int maxBlock, int channelCount)
    {
        rate = sampleRate; channels = channelCount;
        for (int k = 1; k < choices; ++k)
            for (auto* o : { &overs[k].shape, &overs[k].shave })
            {
                *o = std::make_unique<Oversampler> ((size_t) channels, (size_t) stagesFor (k), Oversampler::filterHalfBandFIREquiripple, true, true);
                (*o)->initProcessing ((size_t) maxBlock);
            }
        blockSize = maxBlock; lead = (int) std::lround (rate * 0.0003);
        warm.setSize (channels, maxBlock); dip = Dip::none; dipAt = 0; dipLength = std::max (1, (int) (rate * 0.005)); choice = now.oversampling;
        for (auto& l : limit) l.prepare (rate, 0.003, false);
        for (auto& g : guard) g.prepare (rate, 0.001, true);
        for (auto& o : peaks) o.prepare (rate, 0.03);
        for (auto& e : edge) e.prepare (rate, 0.00015);
        int most = 0; for (int k = 0; k < choices; ++k) most = std::max (most, std::max (lead, delayOf (k)));
        lineSize = 1; while (lineSize < most + guard[0].latency() + memory + maxBlock + 1) lineSize *= 2;
        ridden.setSize (channels, lineSize); going.assign ((size_t) lineSize, 0.0f); held.assign ((size_t) lineSize, 1.0f);
        roofs.assign ((size_t) maxBlock, 0.0f); for (auto& e : edges) e.assign ((size_t) maxBlock, 0.0f);
        delaySize = 1; while (delaySize < 2 * most + limit[0].latency() + guard[0].latency() + memory + maxBlock + 1) delaySize *= 2;
        dry.setSize (channels, delaySize);
        tapA.setSize (1, maxBlock); tapB.setSize (1, maxBlock); tapC.setSize (1, maxBlock); tapD.setSize (1, maxBlock);
        inMeter.prepare (rate); outMeter.prepare (rate);
        match.prepare (rate, 0.25); differenceMix.prepare (rate); input.prepare (rate); output.prepare (rate);
        columnLength = std::max (1, (int) std::lround (rate / columnsPerSecond));
        choose(); reset();
    }

    void set (const Settings& s) { now = s; push(); }

    void reset()
    {
        if (choice != now.oversampling) { choice = now.oversampling; choose(); }
        dip = Dip::none; dipAt = 0; push();
        clearShapers(); for (auto& s : shapers) s.reset(); follower.reset();
        for (auto& l : limit) l.reset();
        for (auto& g : guard) g.reset();
        for (auto& o : peaks) o.reset();
        inMeter.reset(); outMeter.reset(); peakSeen = 0;
        match.target = 1; match.snap(); differenceMix.snap(); input.snap(); output.snap(); column = {}; columnAt = 0;
    }

    int getLatency() const { return latencyOf (choice); }
    int latencyOf (int k) const { return delayOf (k) + limit[0].latency() + shaveDelay (k) + guard[0].latency(); }

    template <typename Emit>
    void process (float* const* data, int n, Emit&& emit)
    {
        const int mask = delaySize - 1; float loudestIn = 0;
        for (int i = 0; i < n; ++i)
        {
            const float g = input.next();
            for (int c = 0; c < channels; ++c) { data[c][i] *= g; dry.setSample (c, (dryAt + i) & mask, data[c][i]); loudestIn = std::max (loudestIn, std::abs (data[c][i])); }
        }

        // Only the change comes back down, on top of the sound as it was. So whatever is left alone
        // stays exactly as it came in, highs included. And without a change there is nothing to run.
        if (choice == 0) { shape (data, n); addTo (data, n, dry, dryAt, delaySize); }
        else if (idle (loudestIn, n)) rest (data, n);
        else
        {
            juce::dsp::AudioBlock<float> block (data, (size_t) channels, (size_t) n); auto& over = *overs[choice].shape;
            if (shapeRests) { shapeRests = false; wake(); }
            auto up = over.processSamplesUp (block);
            float* os[2] = { up.getChannelPointer (0), channels > 1 ? up.getChannelPointer (1) : nullptr };
            shape (os, n);
            over.processSamplesDown (block); addTo (data, n, dry, dryAt, delaySize);
        }

        shave (data, n);

        for (int i = 0; i < n; ++i)
        {
            float x[2] = {}, plain[2] = {}, out[2] = {}, last = 1, before = 0, roof = 0, loudest = 0;
            for (int c = 0; c < channels; ++c) { x[c] = data[c][i]; last = std::min (last, guard[c].process (x[c], before, roof)); }
            const size_t then = (size_t) ((lineAt + i - afterRide()) & (lineSize - 1));

            // Both meters hear the output gain, so the loudness match between them doesn't move with it.
            const float o = output.next() * dipped(), m = match.next(), d = differenceMix.next();
            for (int c = 0; c < channels; ++c)
            {
                loudest = std::max (loudest, std::abs (x[c]));
                plain[c] = o * dry.getSample (c, (dryAt + i - getLatency()) & mask);
                out[c] = o * x[c];
                data[c][i] = out[c] - d * m * plain[c];
            }
            inMeter.add (plain, channels); outMeter.add (out, channels);
            peakSeen = std::max (peakSeen, loudest * o);

            auto keep = [] (float& a, float v) { a = std::max (a, v); };
            keep (column.stage[0], tapA.getSample (0, i)); keep (column.stage[1], tapB.getSample (0, i));
            keep (column.beforeClip, tapC.getSample (0, i)); keep (column.stage[2], tapD.getSample (0, i));
            keep (column.beforeLimit, going[then]); keep (column.stage[3], loudest);
            column.reduction = std::min (column.reduction, held[then] * last);
            if (++columnAt >= columnLength) { column.clipFirst = active == 1; emit (column); column = {}; columnAt = 0; }
        }
        dryAt = (dryAt + n) & mask; lineAt = (lineAt + n) & (lineSize - 1);
        if (dip == Dip::down && dipAt >= dipLength)      // silent now: change over, and come back once the delays are full again
        {
            choice = now.oversampling; choose(); clearShapers(); dip = Dip::wait; dipAt = 0;
        }

        // How much louder the finished sound is, from the last three seconds of both. Taken out of the difference.
        if (inMeter.shortEnergy > 1.0e-7 && outMeter.shortEnergy > 1.0e-7)
            match.target = (float) std::sqrt (juce::jlimit (0.001, 100.0, outMeter.shortEnergy / inMeter.shortEnergy));
    }

    Loudness inMeter, outMeter;
    float peakSeen = 0;

private:
    using Oversampler = juce::dsp::Oversampling<float>;
    static constexpr int choices = 4, memory = 1024;        // memory: more than the filters look back
    enum class Dip { none, down, wait, up };

    // 4x, 8x and 16x are for 44.1 and 48 kHz. Higher rates need half or a quarter of that for the same result.
    int stagesFor (int k) const { return std::max (1, k + 1 - (rate < 60000 ? 0 : rate < 120000 ? 1 : 2)); }
    int delayOf (int k) const { return k == 0 ? 0 : (int) std::lround (overs[k].shape->getLatencyInSamples()); }
    int shaveDelay (int k) const { return k == 0 ? lead : delayOf (k); }

    // Sets everything up for the choice. Controls that are on their way somewhere carry on from where they are.
    void choose()
    {
        factor = choice == 0 ? 1 : 1 << stagesFor (choice); overDelay = delayOf (choice);
        for (auto& s : shapers) s.prepare (rate * factor);
        follower.prepare (rate);
    }
    // Empties the delays and filters. What follows the level of the sound stays as it is.
    void clearShapers()
    {
        active = now.clipFirst ? 1 : 0; fade = 0; shapeRests = shaveRests = false; quietFor = 0;
        for (int k = 1; k < choices; ++k) { overs[k].shape->reset(); overs[k].shave->reset(); }
        dry.clear(); dryAt = 0; ridden.clear(); std::fill (going.begin(), going.end(), 0.0f); std::fill (held.begin(), held.end(), 1.0f); lineAt = 0;
        for (auto& e : edge) { e.target = 0; e.snap(); }
    }
    float dipped()      // a short dip in the sound while the choice changes
    {
        if (dip == Dip::none) { if (choice == now.oversampling) return 1; dip = Dip::down; dipAt = 0; }
        const int length = dip == Dip::wait ? getLatency() + dipLength : dipLength; const float at = std::min (1.0f, (float) dipAt / (float) length);
        if (dip == Dip::down) { ++dipAt; return 1 - at; }
        if (dip == Dip::wait) { if (++dipAt >= length) { dip = Dip::up; dipAt = 0; } return 0; }
        if (++dipAt >= length) dip = Dip::none;
        return at;
    }

    // The sound as it was, `overDelay` ago, plus the change that is in `data`.
    void addTo (float* const* data, int n, const juce::AudioBuffer<float>& line, int at, int size) const
    { for (int c = 0; c < channels; ++c) { const float* from = line.getReadPointer (c); for (int i = 0; i < n; ++i) data[c][i] += from[(at + i - overDelay) & (size - 1)]; } }

    // Whether Inflate and Clip have had nothing to do for a while, and have nothing to do now.
    bool idle (float loudest, int n)
    {
        const auto& s = shapers[active]; const auto& k = s.clip;
        const bool clips = ! k.on.settledAt (0) && (k.protect || ! k.gain.settledAt (1) || ! k.bassGain.settledAt (1) || k.ceiling.value != k.ceiling.target || k.hard.value != k.hard.target
                                                    || loudest > 0.6f * k.ceiling.value * (0.3f + 0.6999f * k.hard.value));      // 0.6: room for the peaks between samples
        if (clips || ! s.inflate.amount.settledAt (0) || fade > 0 || active != (now.clipFirst ? 1 : 0)) { quietFor = 0; return false; }
        quietFor = std::min (quietFor + n, 1 << 28); return quietFor > (int) (rate * 0.1);
    }
    void rest (float* const* data, int n)
    {
        if (! shapeRests) { shapeRests = true; follower.take (shapers[active], 1.0f / (float) factor); follower.inflate.amount.value = follower.inflate.amount.target = 0; }
        for (int i = 0; i < n; ++i)
        {
            float x[2] = {}, seen[2] = {}; for (int c = 0; c < channels; ++c) { const float* d = dry.getReadPointer (c); x[c] = d[(dryAt + i - overDelay) & (delaySize - 1)]; seen[c] = d[(dryAt + i - overDelay / 2) & (delaySize - 1)]; data[c][i] = x[c]; }
            const float a = top (seen, channels); for (auto* t : { &tapA, &tapB, &tapC, &tapD }) t->setSample (0, i, a);
            float unused[2]; follower.inflate.process (seen, channels); follower.clip.process (seen, channels, unused);      // these know how loud it has been when they are needed again
        }
        // Controls without a sound of their own still move.
        for (auto& s : shapers) for (auto* g : { &s.inflate.style, &s.clip.gain, &s.clip.ceiling, &s.clip.hard }) g->snap();
    }
    // Runs the last moments through the filters again, so they carry on as if they had never stopped.
    void wake()
    {
        for (auto& s : shapers) s.take (follower, (float) factor);
        auto& over = *overs[choice].shape; over.reset();
        for (int back = memory; back > 0;)
        {
            const int n = std::min (back, blockSize); for (int c = 0; c < channels; ++c) for (int i = 0; i < n; ++i) warm.setSample (c, i, dry.getSample (c, (dryAt - back + i) & (delaySize - 1)));
            juce::dsp::AudioBlock<float> block (warm.getArrayOfWritePointers(), (size_t) channels, (size_t) n); over.processSamplesUp (block); back -= n;
        }
    }

    struct Shaper
    {
        void prepare (double r) { inflate.prepare (r); clip.prepare (r); }
        void reset() { inflate.reset(); clip.reset(); }
        // Takes over what another one knows about the level of the sound. `times`: how many of its samples go in one of the other's.
        void take (const Shaper& o, float times)
        {
            const auto level = [times] (Peak& to, const Peak& from) { to.value = from.value; to.wait = (int) ((float) from.wait * times); };
            const auto low = [] (LowEnd& to, const LowEnd& from) { to.s1 = from.s1; to.s2 = from.s2; };
            for (int c = 0; c < 2; ++c) { low (inflate.low[c], o.inflate.low[c]); low (clip.low[c], o.clip.low[c]); }
            level (inflate.bass, o.inflate.bass); level (inflate.body, o.inflate.body); level (clip.bass, o.clip.bass);
            clip.bassGain.value = o.clip.bassGain.value; clip.bassGain.target = o.clip.bassGain.target;
        }
        Inflate inflate; Clip clip;
    };

    static float top (const float* x, int ch) { return ch > 1 ? std::max (std::abs (x[0]), std::abs (x[1])) : std::abs (x[0]); }

    void run (int which, float* x, float& middle, float& beforeClip)
    {
        auto& s = shapers[which]; float pre[2] = {};
        if (which == 0) { s.inflate.process (x, channels); middle = top (x, channels); s.clip.process (x, channels, pre); }
        else            { s.clip.process (x, channels, pre); middle = top (x, channels); s.inflate.process (x, channels); }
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
            float a = 0, b = 0, p = 0, d = 0;
            for (int k = 0; k < factor; ++k)
            {
                const int j = i * factor + k;
                float x[2] = { os[0][j], channels > 1 ? os[1][j] : 0.0f }, mid = 0, pre = 0;
                const float was[2] = { x[0], x[1] };
                a = std::max (a, top (x, channels));
                if (fade > 0)
                {
                    float old[2] = { x[0], x[1] }, u1, u2;
                    run (1 - active, old, u1, u2); run (active, x, mid, pre);
                    for (int c = 0; c < channels; ++c) x[c] += fade * (old[c] - x[c]);
                    fade -= step;
                }
                else run (active, x, mid, pre);
                b = std::max (b, mid); p = std::max (p, pre); d = std::max (d, top (x, channels));
                for (int c = 0; c < channels; ++c) os[c][j] = x[c] - was[c];
            }
            tapA.setSample (0, i, a); tapB.setSample (0, i, b); tapC.setSample (0, i, p); tapD.setSample (0, i, d);
        }
    }

    int afterRide() const { return shaveDelay (choice) + guard[0].latency(); }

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
            held[at] = 1;
            for (int c = 0; c < channels; ++c)
            {
                held[at] = std::min (held[at], limit[c].process (x[c], before[c], roof));
                const float over = peaks[c].next (std::abs (x[c]) / roof) - 1.0f;
                edge[c].target = juce::jlimit (0.0f, 0.3f, over);
                edges[c][(size_t) i] = edge[c].next();
                data[c][i] = x[c]; ridden.setSample (c, (int) at, x[c]);
            }
            roofs[(size_t) i] = roof;
            going[at] = top (before, channels);
        }
        const int late = shaveDelay (choice);
        bool any = false; for (int c = 0; c < channels; ++c) any = any || limit[c].sinceOver < limit[c].latency() + (int) (rate * 0.1);
        if (! any)      // nothing to cut
        {
            shaveRests = choice > 0; for (int c = 0; c < channels; ++c) for (int i = 0; i < n; ++i) data[c][i] = ridden.getSample (c, (lineAt + i - late) & mask);
            return;
        }
        if (choice == 0)
        {
            for (int i = 0; i < n; ++i)
            {
                const int at = (lineAt + i - late) & mask; const float roof = roofs[(size_t) i]; float most = roof;
                for (int c = 0; c < channels; ++c) { const float x = ridden.getSample (c, at); most = std::max (most, std::abs (x)); data[c][i] = roof * Clip::shape (x / roof, std::min (0.9999f, 1.0f - edges[c][(size_t) i])); }
                held[(size_t) at] *= roof / most;
            }
            return;
        }
        auto& over = *overs[choice].shave;
        if (shaveRests)
        {
            shaveRests = false; over.reset();
            for (int back = memory; back > 0;)
            {
                const int m = std::min (back, blockSize); for (int c = 0; c < channels; ++c) for (int i = 0; i < m; ++i) warm.setSample (c, i, ridden.getSample (c, (lineAt - back + i) & mask));
                juce::dsp::AudioBlock<float> before (warm.getArrayOfWritePointers(), (size_t) channels, (size_t) m); over.processSamplesUp (before); back -= m;
            }
        }
        juce::dsp::AudioBlock<float> block (data, (size_t) channels, (size_t) n);
        auto up = over.processSamplesUp (block);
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
        over.processSamplesDown (block); addTo (data, n, ridden, lineAt, lineSize);
    }

    void push()
    {
        for (auto* one : { &shapers[0], &shapers[1], &follower })
        {
            auto& s = *one;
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
        input.target = dbToGain (now.input); output.target = dbToGain (now.output); differenceMix.target = now.difference ? 1.0f : 0.0f;
    }

    Settings now;
    double rate = 48000;
    int channels = 2, factor = 8, overDelay = 0, delaySize = 1, dryAt = 0, active = 0, columnLength = 256, columnAt = 0;
    float fade = 0;
    int choice = 0, blockSize = 1, lead = 0, quietFor = 0, dipAt = 0, dipLength = 1; Dip dip = Dip::none;
    bool shapeRests = false, shaveRests = false;
    struct Pair { std::unique_ptr<Oversampler> shape, shave; } overs[choices];      // none for Off
    juce::AudioBuffer<float> warm;
    Shaper follower;                // listens at the song's own rate while the others rest
    Shaper shapers[2];              // 0: Inflate then Clip. 1: Clip then Inflate.
    Limit limit[2], guard[2];       // left and right
    Peak peaks[2];
    Glide edge[2];
    int lineSize = 1, lineAt = 0;
    juce::AudioBuffer<float> ridden;
    std::vector<float> going, held, roofs, edges[2];
    juce::AudioBuffer<float> dry, tapA, tapB, tapC, tapD;
    Glide input, output, match, differenceMix;
    Column column;
};
