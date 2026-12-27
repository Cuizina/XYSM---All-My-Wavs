#pragma once
#include "Lift.h"
#include "Limit.h"
#include "Loudness.h"

struct Settings
{
    float input = 0, lift = 0, ceiling = -1, hard = 0.3f, output = 0;
    bool liftOn = true, limitOn = true, difference = false;
};

// One sliver of the picture: the highest level at each point along the way.
struct Column
{
    float lifted = 0, limited = 0, reduction = 1;
    float lift = 0;                 // how much louder Lift made this moment, in dB
    bool heard = false;             // false when it is too quiet to say
};

// The whole path: input gain > Lift > Limit > output gain (down only) > meters.
class Engine
{
public:
    static constexpr double columnsPerSecond = 160.0;

    void prepare (double rate, int channelCount)
    {
        channels = channelCount;
        lift.prepare (rate); for (auto& l : limit) l.prepare (rate);
        delaySize = 1; while (delaySize < getLatency() + 2) delaySize *= 2;
        for (auto& d : dry) d.assign ((size_t) delaySize, 0.0f);
        inMeter.prepare (rate); outMeter.prepare (rate);
        for (auto* g : { &input, &output, &differenceMix }) g->prepare (rate);
        columnLength = std::max (1, (int) std::lround (rate / columnsPerSecond));
        reset();
    }

    void set (const Settings& s) { now = s; push(); }

    void reset()
    {
        push();
        lift.reset(); for (auto& l : limit) l.reset();
        for (auto& d : dry) std::fill (d.begin(), d.end(), 0.0f);
        for (auto* g : { &input, &output, &differenceMix }) g->snap();
        dryAt = 0; inMeter.reset(); outMeter.reset(); peakSeen = 0; column = {}; columnAt = 0; energyIn = energyOut = 0;
    }

    int getLatency() const { return lift.latency() + limit[0].latency(); }

    template <typename Emit>
    void process (float* const* data, int n, Emit&& emit)
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = input.next(), o = output.next(), d = differenceMix.next();
            float x[2] = {}, before[2] = {}, plain[2] = {}, out[2] = {};
            for (int c = 0; c < channels; ++c) { x[c] = data[c][i] * g; dry[c][(size_t) dryAt] = x[c]; }

            lift.process (x, channels, before);
            for (int c = 0; c < channels; ++c)
            {
                column.lifted = std::max (column.lifted, std::abs (x[c]));
                energyIn += (double) before[c] * before[c]; energyOut += (double) x[c] * x[c];
                column.reduction = std::min (column.reduction, limit[c].process (x[c]));
                column.limited = std::max (column.limited, std::abs (x[c]));

                // Both meters hear the output gain, so the difference between them doesn't move with it.
                plain[c] = o * dry[c][(size_t) ((dryAt - getLatency() + delaySize) & (delaySize - 1))];
                out[c] = o * x[c]; peakSeen = std::max (peakSeen, std::abs (out[c]));
                data[c][i] = out[c] - d * plain[c];
            }
            inMeter.add (plain, channels); outMeter.add (out, channels);
            dryAt = (dryAt + 1) & (delaySize - 1);

            if (++columnAt >= columnLength)
            {
                column.heard = energyIn > 1.0e-6 * columnLength * channels;
                column.lift = column.heard ? (float) (10 * std::log10 (energyOut / energyIn)) : 0.0f;
                emit (column); column = {}; columnAt = 0; energyIn = energyOut = 0;
            }
        }
    }

    // How much louder the finished sound is over the last three seconds.
    float louder() const { return inMeter.shortTerm > -60 && outMeter.shortTerm > -60 ? outMeter.shortTerm - inMeter.shortTerm : 0.0f; }

    Loudness inMeter, outMeter;
    float peakSeen = 0;

private:
    void push()
    {
        lift.amount.target = now.liftOn ? now.lift : 0.0f;
        for (auto& l : limit) { l.ceiling.target = dbToGain (now.ceiling); l.hard.target = now.hard; l.on.target = now.limitOn ? 1.0f : 0.0f; }
        input.target = dbToGain (now.input); output.target = dbToGain (now.output); differenceMix.target = now.difference ? 1.0f : 0.0f;
    }

    Settings now;
    int channels = 2, delaySize = 1, dryAt = 0, columnLength = 300, columnAt = 0;
    Lift lift;
    Limit limit[2];                 // left and right
    std::vector<float> dry[2];
    Glide input, output, differenceMix;
    double energyIn = 0, energyOut = 0;
    Column column;
};
