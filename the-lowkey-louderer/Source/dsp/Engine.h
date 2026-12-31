#pragma once
#include "Lift.h"
#include "Limit.h"
#include "Loudness.h"

struct Settings
{
    float input = 0, lift = 0, ceiling = -1, hard = 0.3f, output = 0;
    bool liftOn = true, limitOn = true;
    float push = 0;                 // gain into Limit
};

// One sliver of the picture: the highest level at each point along the way.
struct Column
{
    float lifted = 0, pushed = 0, limited = 0, reduction = 1;      // after Lift, going into Limit and coming out
    float lift = 0;                 // how much louder Lift made this moment, in dB
    bool heard = false;             // false when it is too quiet to say
};

// The whole path: input gain > Lift > gain > Limit > output gain (down only).
class Engine
{
public:
    static constexpr double columnsPerSecond = 160.0;

    void prepare (double rate, int channelCount)
    {
        channels = channelCount;
        lift.prepare (rate); for (auto& l : limit) l.prepare (rate); for (auto& m : meter) m.prepare();
        delaySize = 1; while (delaySize < getLatency() + 2) delaySize *= 2;
        for (auto& d : dry) d.assign ((size_t) delaySize, 0.0f);
        inMeter.prepare (rate); outMeter.prepare (rate);
        for (auto* g : { &input, &push, &output }) g->prepare (rate);
        columnLength = std::max (1, (int) std::lround (rate / columnsPerSecond));
        reset();
    }

    void set (const Settings& s) { now = s; aim(); }

    void reset()
    {
        aim();
        lift.reset(); for (auto& l : limit) l.reset(); for (auto& m : meter) m.reset();
        for (auto& d : dry) std::fill (d.begin(), d.end(), 0.0f);
        for (auto* g : { &input, &push, &output }) g->snap();
        dryAt = 0; level = 0; inMeter.reset(); outMeter.reset(); column = {}; columnAt = 0; energyIn = energyOut = 0;
    }

    int getLatency() const { return lift.latency() + limit[0].latency(); }

    template <typename Emit>
    void process (float* const* data, int n, Emit&& emit)
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = input.next(), into = push.next(), o = output.next();
            float x[2] = {}, before[2] = {}, plain[2] = {};
            for (int c = 0; c < channels; ++c) { x[c] = data[c][i] * g; dry[c][(size_t) dryAt] = x[c]; }

            lift.process (x, channels, before);
            for (int c = 0; c < channels; ++c)
            {
                column.lifted = std::max (column.lifted, std::abs (x[c]));
                energyIn += (double) before[c] * before[c]; energyOut += (double) x[c] * x[c];
                x[c] *= into; column.pushed = std::max (column.pushed, std::abs (x[c]));
                column.reduction = std::min (column.reduction, limit[c].process (x[c]));
                column.limited = std::max (column.limited, std::abs (x[c]));

                plain[c] = dry[c][(size_t) ((dryAt - getLatency() + delaySize) & (delaySize - 1))];
                data[c][i] = o * x[c]; level = std::max (level, meter[c].next (data[c][i], level * 0.3f));
            }
            inMeter.add (plain, channels); outMeter.add (x, channels);
            dryAt = (dryAt + 1) & (delaySize - 1);

            if (++columnAt >= columnLength)
            {
                column.heard = energyIn > 1.0e-6 * columnLength * channels;
                column.lift = column.heard ? (float) (10 * std::log10 (energyOut / energyIn)) : 0.0f;
                emit (column); column = {}; columnAt = 0; energyIn = energyOut = 0;
            }
        }
    }

    // How much louder Lift and Limit together made the sound, over the last three seconds.
    float louder() const { return inMeter.shortTerm > -60 && outMeter.shortTerm > -60 ? outMeter.shortTerm - inMeter.shortTerm : 0.0f; }

    float level = 0;                // the highest true peak going out. Whoever reads it sets it back to 0

private:
    void aim()
    {
        lift.amount.target = now.liftOn ? now.lift : 0.0f; lift.hard.target = now.hard;
        for (auto& l : limit) { l.ceiling.target = dbToGain (now.ceiling); l.hard.target = now.hard; l.on.target = now.limitOn ? 1.0f : 0.0f; }
        input.target = dbToGain (now.input); push.target = now.limitOn ? dbToGain (now.push) : 1.0f; output.target = dbToGain (now.output);
    }

    Settings now;
    int channels = 2, delaySize = 1, dryAt = 0, columnLength = 300, columnAt = 0;
    Lift lift;
    Limit limit[2];                 // left and right
    Between meter[2];
    std::vector<float> dry[2];
    Glide input, push, output;
    Loudness inMeter, outMeter;      // before and after, both without the output gain
    double energyIn = 0, energyOut = 0;
    Column column;
};
