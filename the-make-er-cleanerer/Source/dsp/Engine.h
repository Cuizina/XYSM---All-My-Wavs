#pragma once
#include "Shape.h"
#include "Heard.h"
#include "Spectral.h"

// Up to six bands. A dynamic band turns its whole range down while that range is loud; a spectral band only turns down
// what sticks out inside it. With Gain at 0, everything is flat until a band goes over its threshold.
//
// The sound is delayed by half an FFT (512 samples at 48 kHz), so that the spectral side looks at exactly what is about
// to be heard, and fast bands can catch the very start of a hit.
//
// A band can also move to the sound of another track, the sidechain. It then works on this sound as always, but its level,
// its threshold and what sticks out all come from the other one.
struct Engine
{
    void prepare (double sampleRate)
    {
        rate = sampleRate; spectral.prepare (rate); listener.prepare (rate); sideListener.first = 0.5f; sideListener.prepare (rate);
        latency = spectral.size / 2; hop = spectral.hop; looking = (int) (rate * 0.005);
        for (auto* all : { ring, other }) for (int c = 0; c < 2; ++c) all[c].assign ((size_t) spectral.size * 2, 0.0f);
        for (auto& d : dry) d.assign ((size_t) hop, 0.0f); for (auto& w : wet) w.assign ((size_t) hop, 0.0f);
        for (auto* g : { &input, &mix, &output, &difference, &soloed }) g->prepare (rate);
        breath = 1 - (float) std::exp (-1.0 / (rate * 0.6)); slow = 1 - (float) std::exp (-1.0 / (rate * 0.15)); move = 1 - (float) std::exp (-(double) step / (rate * 0.03));
        reset();
    }
    void reset()
    {
        for (auto* all : { ring, other }) for (int c = 0; c < 2; ++c) std::fill (all[c].begin(), all[c].end(), 0.0f);
        write = 0; inHop = 0; spectral.reset();
        input.target = dbToGain (settings.input); mix.target = settings.mix; output.target = dbToGain (settings.output); difference.target = settings.difference ? 1.0f : 0.0f;
        for (auto* g : { &input, &mix, &output, &difference }) g->snap();
        soloed.value = soloed.target = 0; soloBand = -1;
        for (int i = 0; i < bandCount; ++i) { auto& b = bands[i]; b = {}; b.shape = settings.bands[i]; b.target = b.shape; b.strength = b.was = active (b.shape) ? 1.0f : 0.0f; b.threshold = b.goal = thresholdOf (b.shape); tune (i); }
    }
    void set (const Settings& s)
    {
        settings = s;
        input.target = dbToGain (s.input); mix.target = s.mix; output.target = dbToGain (s.output); difference.target = s.difference ? 1.0f : 0.0f;
        for (int i = 0; i < bandCount; ++i) bands[i].target = s.bands[i];
    }
    int getLatency() const { return latency; }
    static bool active (const BandSettings& b) { return b.used && b.on; }
    float thresholdOf (const BandSettings& b) const
    {
        if (! b.autoThreshold) return b.threshold;
        if (! b.sidechain) return (listens ? heard : usual).threshold (b);
        auto all = b; all.channel = stereo; return (listens ? heardSide : usual).threshold (all);        // the other track is always heard whole
    }

    // While it listens the thresholds stay where they are, except the first time.
    void turnListening (bool on, bool again = true)
    {
        if (on == listens) return;
        listens = on; news = true; listening = sideListening = false; if (on && again) listen();
    }
    void listen() { listener.start(); listening = true; listenToSide(); }
    void listenToSide() { sideListener.start(); sideListening = true; }

    // otherLeft and otherRight: the sidechain, or nothing.
    void process (float* left, float* right, int n, const float* otherLeft = nullptr, const float* otherRight = nullptr)
    {
        usesSide = false; for (const auto& b : settings.bands) usesSide = usesSide || (active (b) && b.sidechain);
        if (usesSide && listens && ! everSide && ! sideListening) listenToSide();
        while (n > 0)
        {
            const int now = std::min ({ n, hop - inHop, step - inHop % step });
            run (left, right, now, otherLeft, otherRight);
            left += now; if (right != nullptr) right += now; n -= now;
            if (otherLeft != nullptr) otherLeft += now; if (otherRight != nullptr) otherRight += now;
        }
    }

    // For the window, read after each block.
    struct Shown { float level = 0, change = 0, bell = 0, threshold = -24, attack = 20, release = 150; };
    std::array<Shown, bandCount> shown;
    Spectral spectral;
    Heard heard, heardSide;          // the sound itself, and the sidechain
    const Heard usual;               // what it goes by with listening off
    float heardAt = -100;            // how loud the sound was that it listened to, in dB
    bool listening = false, everListened = false, sideListening = false, everSide = false, news = false, listens = false;
    int solo = -1;                   // the band to hear alone, or -1
    float progress() const { return listening ? listener.progress() : 1.0f; }

private:
    static constexpr int step = 16;         // controls move this often, in samples

    struct Band
    {
        BandSettings shape, target;
        float strength = 0, was = 0;        // fades a band in and out when it is switched or changed. was: at the start of this step
        float threshold = -24, goal = -24;  // the threshold glides to its goal
        float wanted = 0, change = 0;       // in dB: where the gain is going, and where it is
        float most = 0;                     // the deepest spectral cut
        float level = -90, usual = -90, held = 0, attack = 20, release = 150;
        bool wasByHand = false;
        Ear ear; Ear::Memory heard[2]; Peak peak;
        Filter filter; Filter::Memory memory[2];
        float up = 0, down = 0;             // attack and release as steps per sample
    };

    void tune (int i)
    {
        auto& b = bands[i]; const auto& s = b.shape;
        b.filter.tune (rate, s.freq, widthToQ (s.width, s.kind), s.kind); b.ear.tune (rate, s);
        b.peak.prepare (rate, s.kind == lowShelf ? 30.0 : std::max (30.0, s.freq / (s.kind == bell ? 2.5 : 1.0)));
        for (int k = 0; k < Spectral::points; ++k) spectral.parts[i].share[(size_t) k] = part (shapeShare (s, Spectral::hz (k))); spectral.parts[i].reach();
    }

    // Lets a band's settings glide, 16 samples at a time. What can't glide waits until the band has faded out.
    void follow (int i)
    {
        auto& b = bands[i]; auto &s = b.shape; const auto& t = b.target;
        const bool swap = s.mode != t.mode || s.channel != t.channel || s.kind != t.kind || s.sidechain != t.sidechain || (s.used != t.used && std::abs (std::log2 (s.freq / t.freq)) > 0.01f);
        const float to = active (t) && active (s) && ! swap ? 1.0f : 0.0f, by = (float) (step / (rate * 0.012));
        b.was = b.strength; b.strength = b.strength < to ? std::min (to, b.strength + by) : std::max (to, b.strength - by);
        bool changed = false;
        if (b.strength == 0 && b.was == 0 && (swap || ! active (s)))
        {
            if (swap || active (t) || s.freq != t.freq || s.width != t.width) { for (auto& m : b.memory) m = {}; for (auto& m : b.heard) m = {}; b.peak.reset(); b.change = b.wanted = b.held = b.most = 0; b.usual = b.level = -90; spectral.parts[i].cut.fill (0); spectral.parts[i].busy = false; changed = true; }
            s = t; if (active (t)) b.goal = b.threshold = thresholdOf (s);
        }
        else
        {
            s.used = t.used; s.on = t.on; s.autoThreshold = t.autoThreshold; s.threshold = t.threshold; s.autoAttack = t.autoAttack; s.autoRelease = t.autoRelease; s.attack = t.attack; s.release = t.release;
            s.gain += (t.gain - s.gain) * move; if (std::abs (t.gain - s.gain) < 0.001f) s.gain = t.gain;
            s.range += (t.range - s.range) * move; if (std::abs (t.range - s.range) < 0.001f) s.range = t.range;
            s.sharp += (t.sharp - s.sharp) * move;
            if (s.freq != t.freq) { s.freq *= std::pow (t.freq / s.freq, move); if (std::abs (s.freq / t.freq - 1) < 0.0005f) s.freq = t.freq; changed = true; }
            if (s.width != t.width) { s.width += (t.width - s.width) * move; if (std::abs (s.width - t.width) < 0.002f) s.width = t.width; changed = true; }
        }
        if (changed) tune (i);
        if (changed || news || ! s.autoThreshold || b.wasByHand) b.goal = thresholdOf (s);
        b.wasByHand = ! s.autoThreshold;
        b.threshold += (b.goal - b.threshold) * move;

        // On automatic, a sudden hit in the lows gets more time to come through, and a band that has been
        // held down for a while lets go more slowly than one that only caught a short peak.
        const float bass = part (std::log2 (2500.0f / s.freq) / 3.0f), sudden = part ((b.level - b.usual - 4) * 0.125f), steady = b.change + b.most == 0 ? 0.0f : part (b.held / (b.change + b.most));
        b.attack = s.autoAttack ? usualAttack (s) * (s.sidechain ? 1 : 1 + 1.2f * bass * sudden) : s.attack;
        b.release = s.autoRelease ? usualRelease (s) * (s.sidechain ? 1 : 0.6f + 0.9f * steady) : s.release;
        b.up = 1 - (float) std::exp (-1000.0 / (rate * b.attack)); b.down = 1 - (float) std::exp (-1000.0 / (rate * b.release));
    }

    // How far a band goes for a level this far over its threshold: gently at first, never past its range.
    static float reach (float over, float range)
    {
        const float soft = over <= -3 ? 0 : over >= 3 ? over : (over + 3) * (over + 3) / 12;
        return range == 0 ? 0 : range * (1 - std::exp (-0.75f * soft / std::abs (range)));
    }

    void run (float* left, float* right, int n, const float* otherLeft, const float* otherRight)
    {
        const bool two = right != nullptr; const int size = spectral.size;
        if (inHop % step == 0) { for (int i = 0; i < bandCount; ++i) follow (i); news = false; }

        for (int i = 0; i < n; ++i)
        {
            const float a = otherLeft != nullptr ? otherLeft[i] : 0, b = otherRight != nullptr ? otherRight[i] : a; const int at = write + i;
            other[0][(size_t) at] = other[0][(size_t) (at + size)] = a; other[1][(size_t) at] = other[1][(size_t) (at + size)] = b;
            if (sideListening && usesSide)
            {
                if (sideListener.add (a, b) && (sideListener.done() || ! everSide)) { float loud; sideListener.read (heardSide, loud); news = true; }
                if (sideListener.done()) { sideListening = false; everSide = true; }
            }
        }
        for (int i = 0; i < n; ++i)
        {
            const float l = left[i], r = two ? right[i] : l;
            const float power = 0.5f * (l * l + r * r); if (power > 1.0e-5f) loudness += (power - loudness) * (1.0 / (rate * 6));
            if (listening)
            {
                if (listener.add (l, r) && (listener.done() || ! everListened)) { listener.read (heard, heardAt); news = true; }
                if (listener.done()) { listening = false; everListened = true; loudness = 0; }
            }
            const float gain = input.next();
            const int at = write + i;       // chunks never cross the end of the ring, since it is a whole number of hops
            ring[0][(size_t) at] = ring[0][(size_t) (at + size)] = l * gain; ring[1][(size_t) at] = ring[1][(size_t) (at + size)] = r * gain;
        }
        for (int k = 0; k < 2; ++k)     // only when there is a band to look for
        {
            bool wants = false; for (auto& b : bands) wants = wants || (b.shape.used && b.shape.mode == Mode::spectral && b.shape.sidechain == (k == 1));
            const auto* from = k == 1 ? other : ring; if (wants) spectral.hear (k, from[0].data() + write, from[1].data() + write, n);
        }
        // A part of the song that is clearly louder than what it listened to: listen again.
        if (listens && ! listening && everListened && loudness > 0 && 10 * std::log10 (loudness) > heardAt + 4) listen();

        const int from = write + size - latency;
        for (int c = 0; c < 2; ++c) { std::copy_n (ring[c].data() + from, n, wet[c].data()); std::copy_n (wet[c].data(), n, dry[c].data()); }
        for (int i = 0; i < bandCount; ++i) if (bands[i].strength > 0 || bands[i].was > 0) runBand (i, n);

        for (int i = 0; i < n; ++i) { middle[i] = 0.5f * (wet[0][(size_t) i] + wet[1][(size_t) i]); sides[i] = 0.5f * (wet[0][(size_t) i] - wet[1][(size_t) i]); }
        const bool cut = ! spectral.idle; spectral.process (middle, sides, n, inHop);
        if (cut) for (int i = 0; i < n; ++i) { wet[0][(size_t) i] = middle[i] + sides[i]; wet[1][(size_t) i] = middle[i] - sides[i]; }

        // Solo: only the range of one band, cut out with steep sides. It fades out before it goes to another band.
        if (inHop % step == 0)
        {
            const bool same = solo >= 0 && solo == soloBand; soloed.target = same ? 1.0f : 0.0f;
            if (soloed.value < 0.001f && ! same) { soloed.value = 0; soloBand = solo; for (auto& m : soloMemory) m = {}; }
            if (soloBand >= 0) { soloShape = bands[soloBand].target; auto& s = soloShape; if (! soloReady || s.freq != soloFreq || s.width != soloWidth || s.kind != soloEar.kind) { soloEar.tune (rate, s); soloFreq = s.freq; soloWidth = s.width; soloReady = true; } }
        }
        for (int i = 0; i < n; ++i)
        {
            const float m = mix.next(), o = output.next(), d = difference.next(), alone = soloed.next();
            for (int c = 0; c < (two ? 2 : 1); ++c)
            {
                const float x = dry[c][(size_t) i], y = m == 1 ? wet[c][(size_t) i] : x + (wet[c][(size_t) i] - x) * m;
                (c == 0 ? left : right)[i] = (d == 0 ? y : y + (x - y - y) * d) * o;
            }
            if (alone > 0)
            {
                const float l = left[i], r = two ? right[i] : l; float a = l, b = r;
                if (soloShape.channel == mid) a = b = 0.5f * (l + r); else if (soloShape.channel == side) { a = 0.5f * (l - r); b = -a; }
                left[i] = l + (soloEar.next (soloMemory[0], a) - l) * alone; if (two) right[i] = r + (soloEar.next (soloMemory[1], b) - r) * alone;
            }
        }
        write = (write + n) % size; inHop += n;
        if (inHop >= hop) { inHop = 0; listenClosely(); }
    }

    void runBand (int which, int n)
    {
        auto& b = bands[which]; const auto& s = b.shape;
        const bool two = s.channel == stereo, whole = two || s.sidechain;      // the other track is always heard whole
        // Fast bands look a little ahead, so a sharp S or cymbal is caught right where it starts. Slow ones let it through.
        const int ahead = std::min (looking, (int) (rate * 0.001 * b.attack));
        const auto* from = s.sidechain ? other : ring; const int at = write + spectral.size - latency + ahead;
        const float *l = from[0].data() + at, *r = from[1].data() + at;
        for (int i = 0; i < n; ++i)
        {
            float x;
            if (whole) x = std::max (std::abs (b.ear.next (b.heard[0], l[i])), std::abs (b.ear.next (b.heard[1], r[i])));
            else x = std::abs (b.ear.next (b.heard[0], 0.5f * (s.channel == side ? l[i] - r[i] : l[i] + r[i])));
            const float level = b.peak.next (x);
            if (((write + i) & 3) == 0)
            {
                b.level = gainToDb (level);
                b.wanted = s.mode == dynamic ? reach (b.level - b.threshold, s.range) : 0;
                b.usual += (b.level - b.usual) * slow * 4; b.held += (b.change + b.most - b.held) * breath * 4;
            }
            b.change += (b.wanted - b.change) * (std::abs (b.wanted) > std::abs (b.change) ? b.up : b.down);
            if (std::abs (b.change) < 1.0e-4f && b.wanted == 0) b.change = 0;
            const float change = (s.gain + b.change) * (b.was + (b.strength - b.was) * (float) (inHop % step + i + 1) / (float) step);
            const auto now = b.filter.at (change);
            if (two) for (int c = 0; c < 2; ++c) wet[c][(size_t) i] = b.memory[c].next (now, wet[c][(size_t) i]);
            else
            {
                float &wl = wet[0][(size_t) i], &wr = wet[1][(size_t) i];
                const float m = 0.5f * (s.channel == mid ? wl + wr : wl - wr), more = b.memory[0].next (now, m) - m;
                wl += more; wr += s.channel == mid ? more : -more;
            }
        }
        shown[(size_t) which] = { b.level, (b.change + b.most) * b.strength, (s.gain + b.change) * b.strength, b.threshold, b.attack, b.release };
    }

    void listenClosely()        // once every hop
    {
        int channels[bandCount]; float strengths[bandCount]; bool looked[2] = {};
        for (int i = 0; i < bandCount; ++i)
        {
            auto& b = bands[i]; const auto& s = b.shape; channels[i] = s.channel; strengths[i] = b.strength;
            const bool wants = s.mode == Mode::spectral && b.strength > 0;
            if (! wants && ! spectral.parts[i].busy) continue;
            const int source = s.sidechain ? 1 : 0; const auto* from = s.sidechain ? other : ring;
            if (! looked[source]) { spectral.look (source, from[0].data() + write, from[1].data() + write); looked[source] = true; }
            const auto each = [&] (float ms) { return 1 - (float) std::exp (-1000.0 * hop / (rate * ms)); };
            spectral.step (i, s, wants ? s.range : 0, std::min (1.1f, (b.level - b.threshold + 2) * 0.1f), each (b.attack), each (b.release));
            b.most = 0; for (float c : spectral.parts[i].cut) if (std::abs (c) > std::abs (b.most)) b.most = c;
        }
        spectral.build (channels, strengths);
    }

    double rate = 48000, loudness = 0;
    Settings settings;
    Band bands[bandCount];
    Listener listener, sideListener;
    bool usesSide = false, soloReady = false;
    int soloBand = -1; float soloFreq = 0, soloWidth = 0;
    BandSettings soloShape; Ear soloEar; Ear::Memory soloMemory[2];
    std::vector<float> ring[2], other[2], dry[2], wet[2];
    float middle[step], sides[step];
    int latency = 512, hop = 128, looking = 240, write = 0, inHop = 0;
    Glide input, mix, output, difference, soloed;
    float breath = 0, slow = 0, move = 0;
};
