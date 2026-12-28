#pragma once
#include "Ease.h"
#include "Half.h"

// Upward compression in three ranges, after what makes OTT sound like OTT, without its downward half.
//
// 1. The ranges are OTT's: split at 88.3 Hz and 2.5 kHz, 24 dB per octave.
// 2. Below its "loud" point each range is pulled up at 1:4.17, OTT's ratio, so a sound 20 dB
//    under it comes up 15 dB. OTT first squashes everything down to about -30 dB and then turns it
//    up again. Here "loud" simply starts near the top, which gives the same density while
//    the hits stay where they are.
// 3. Highs count as loud at almost the same level as mids, though music has far less of them.
//    That is where OTT's sheen comes from. Lows get about a third of the pull.
//    A little of the bass always ends up in the mids. That part is taken out of what the mids add,
//    or their big pull would bring the bass up with it.
// 4. The suck: when a hit lands the pull is gone before it arrives (3 ms ahead), then rushes back at
//    a steady number of dB per second, quicker in the highs than in the lows.
// 5. Highs that stick out get less of the pull, so it does not turn harsh (see Ease.h). And when
//    the highs would end up well over the mids, as in an S, they get a little less altogether.
// 6. Close to silence nothing is pulled up, so a track that stops is really silent.
//
// 7. Half of the loudness all this adds is taken back at the end (see Half.h).
//
// Left and right get the same pull, so the stereo picture stays put.
//
// It can also work on a part of the stereo picture alone: the middle (what both sides share), the
// left of what they don't share, the right of it, or any mix. That part is taken out, goes through all
// of the above by itself, and is added back to the rest, which only passes through the same
// splits so that the two still fit together exactly.
class Suck
{
public:
    static constexpr int bands = 3;

    void prepare (double newRate, int channelCount)
    {
        rate = newRate; channels = channelCount;
        for (auto& s : lower) s.prepare (rate, 88.3);
        for (auto& s : upper) s.prepare (rate, 2500);
        for (auto& s : clear) s.prepare (rate, 100);
        ease.prepare (rate); half.prepare (rate);
        for (int b = 0; b < bands; ++b) { level[b].prepare (rate, hold[b], fall[b]); ahead[b].prepare (rate, 0.003); }
        amount.prepare (rate, 0.03); for (auto& p : part) p.prepare (rate, 0.02);
        for (auto& s : restLower) s.prepare (rate, 88.3);
        for (auto& s : restUpper) s.prepare (rate, 2500);
        size = 1; while (size < latency() + 2) size *= 2;
        for (auto& side : sound) for (auto& line : side) line.assign ((size_t) size, 0.0f);
        for (auto& line : midLift) line.assign ((size_t) size, 0.0f);
        for (auto& line : rest) line.assign ((size_t) size, 0.0f);
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c) { lower[c].reset(); upper[c].reset(); clear[c].reset(); for (auto& line : sound[c]) std::fill (line.begin(), line.end(), 0.0f); std::fill (midLift[c].begin(), midLift[c].end(), 0.0f); std::fill (rest[c].begin(), rest[c].end(), 0.0f); restLower[c].reset(); restUpper[c].reset(); }
        for (auto& p : part) p.snap(); ringing = 0;
        amount.snap(); ease.reset(); half.reset();
        for (int b = 0; b < bands; ++b) { level[b].reset(); ahead[b].reset (0); }
        write = 0;
    }

    // Which parts of the stereo picture get the pull. All three is the whole sound.
    void choose (bool left, bool mid, bool right)
    {
        const float to[3] = { left ? 1.0f : 0.0f, mid ? 1.0f : 0.0f, right ? 1.0f : 0.0f };
        bool same = true; for (int i = 0; i < 3; ++i) { same = same && part[i].target == to[i]; part[i].target = to[i]; }
        if (! same) half.forget();
    }

    // Gain Match: take back all of the added loudness instead of half.
    void match (bool on) { half.match (on); }

    int latency() const { return ahead[0].window; }

    void process (float* const* data, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            float most[bands] = {};
            takeRest (data, i);
            for (int c = 0; c < channels; ++c)
            {
                double low, rest, mid, high;
                lower[c].split (data[c][i], low, rest);
                upper[c].split (rest, mid, high);
                const double split[bands] = { upper[c].turn (low), mid, high };
                double unused, still, lifted; clear[c].next (mid, unused, still, lifted); midLift[c][(size_t) write] = (float) lifted;
                for (int b = 0; b < bands; ++b) { sound[c][b][(size_t) write] = (float) split[b]; most[b] = std::max (most[b], std::abs ((float) split[b])); }
            }

            const float suck = amount.next();
            float whole[bands], now[bands], pulled[bands];
            for (int b = 0; b < bands; ++b)
            {
                // Held as how much is missing from the full pull, so that looking ahead finds the hits.
                now[b] = gainToDb (level[b].next (most[b]));
                whole[b] = -ahead[b].next (-pull (b, now[b]));
            }
            pullAt (suck, whole, now, pulled);
            const float gain[bands] = { dbToGain (pulled[0]), dbToGain (pulled[1]), dbToGain (pulled[2]) };

            const size_t read = (size_t) ((write - latency() + size) & (size - 1));
            float high[2] = {}; for (int c = 0; c < channels; ++c) high[c] = sound[c][2][read];
            if (easeHighs) ease.process (high, channels, pulled[2]);
            for (int c = 0; c < channels; ++c)
            {
                data[c][i] = gain[0] * sound[c][0][read] + sound[c][1][read] + (gain[1] - 1) * midLift[c][read] + sound[c][2][read] + (gain[2] - 1) * high[c];
                half.listen (c, sound[c][0][read] + sound[c][1][read] + sound[c][2][read], data[c][i]);
            }
            if (half.due()) weigh (read, whole, now, suck);
            const float back = halve ? half.gain() : 1.0f;
            for (int c = 0; c < channels; ++c) data[c][i] = data[c][i] * back + rest[c][read];
            write = (write + 1) & (size - 1);
        }
    }

    // How far a range at this level is pulled up at full Suck, in dB.
    static float pull (int b, float db)
    {
        const float under = loud[b] - db, knee = 6;
        const float past = under <= -knee ? 0.0f : under >= knee ? under : (under + knee) * (under + knee) / (4 * knee);
        const float awake = std::min (1.0f, std::max (0.0f, (db + 90) / 24));
        return std::min (highest[b], past * slope[b]) * awake * awake * (3 - 2 * awake);
    }

    bool easeHighs = true, halve = true;    // off only to compare
    Glide amount;                   // the dial, 0 to 1. Halfway is half of the pull, in dB

private:
    // Leaves only the chosen part in data and keeps the rest for later. With everything chosen data isn't touched at all.
    void takeRest (float* const* data, int i)
    {
        const float l = part[0].next(), m = part[1].next(), r = part[2].next();
        const bool all = channels < 2 || (l == 1 && m == 1 && r == 1);
        if (! all) ringing = (int) (rate * 0.5); else if (ringing > 0) --ringing;
        if (ringing == 0) { rest[0][(size_t) write] = rest[1][(size_t) write] = 0; return; }

        const float in[2] = { data[0][i], data[1][i] }, mid = 0.5f * (in[0] + in[1]), side = 0.5f * (in[0] - in[1]);
        if (! all) { data[0][i] = m * mid + l * side; data[1][i] = m * mid - r * side; }
        for (int c = 0; c < 2; ++c)
        {
            double low, above, middle, high;
            restLower[c].split (in[c] - data[c][i], low, above); restUpper[c].split (above, middle, high);
            rest[c][(size_t) write] = (float) (restUpper[c].turn (low) + middle + high);
        }
    }

    // The pull on each range with the dial at some point, less for highs that end up well over the mids.
    void pullAt (float dial, const float* whole, const float* now, float* out) const
    {
        for (int b = 0; b < bands; ++b) out[b] = whole[b] * dial;
        if (easeHighs) out[2] -= dial * std::min (std::min (5.0f, out[2]), 0.5f * std::max (0.0f, now[2] + out[2] - now[1] - out[1]));
    }

    // Tells Half how loud this moment is without the pull and with it. Highs count for more, as they do to the ear.
    void weigh (size_t read, const float* whole, const float* now, float dial)
    {
        double power[3] = {};
        for (int k = 0; k < 3; ++k)
        {
            float g[bands]; pullAt (0.5f * (float) k, whole, now, g);
            for (auto& v : g) v = dbToGain (v);
            for (int c = 0; c < channels; ++c)
            {
                const double low = g[0] * sound[c][0][read], mid = sound[c][1][read] + (g[1] - 1) * midLift[c][read], high = g[2] * sound[c][2][read];
                power[k] += 0.7 * low * low + mid * mid + 2.2 * high * high;
            }
        }
        half.measure (power[0], power[1], power[2], dial);
    }

    //                                              low     mid     high
    static constexpr float loud[bands]    = {      -12,    -12,    -15 };
    static constexpr float slope[bands]   = {    0.28f,  0.76f,  0.76f };      // 0.76 = 1 - 1 / 4.17
    static constexpr float highest[bands] = {       12,     32,     32 };
    static constexpr double fall[bands]   = {    0.084,  0.059,  0.030 };      // seconds per 8.7 dB
    static constexpr double hold[bands]   = {    0.016, 0.0125,  0.006 };

    static Glide on() { Glide g; g.value = g.target = 1; return g; }

    double rate = 48000;
    int channels = 2, size = 1, write = 0;
    Split lower[2], upper[2], restLower[2], restUpper[2];
    Glide part[3] = { on(), on(), on() };   // left, mid, right
    int ringing = 0;
    Ease ease;
    Half half;
    Filter clear[2];
    Peak level[bands];
    Ahead ahead[bands];
    std::vector<float> sound[2][bands], midLift[2], rest[2];
};
