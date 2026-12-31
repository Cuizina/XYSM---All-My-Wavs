#pragma once

#include <juce_dsp/juce_dsp.h>
#include <vector>
#include "Smooth.h"

// Formant: makes a voice sound like a smaller or bigger person without changing its notes.
//
// The sound is cut into short overlapping pieces. For each one, the broad shape of its
// spectrum (the vowel) is separated from the fine lines (the notes), slid up or down, and
// put back. Both sides get the same treatment, so the stereo picture stays put. The
// overall level is held, so the slider changes the tone and not the loudness.
//
// It needs to hear a little ahead (`latency`, about 21 ms); Fkr Upr reports that to the host.
// In the middle the sound isn't touched at all.
class Formant
{
public:
    static constexpr float semitones = 7.0f;        // at either end

    void prepare (double sampleRate)
    {
        int order = 10;
        while ((1 << order) < 0.021 * sampleRate) ++order;
        size = 1 << order;
        hop = size / 4;
        fft = std::make_unique<juce::dsp::FFT> (order);
        window.resize ((size_t) size);
        for (int i = 0; i < size; ++i)
            window[(size_t) i] = (float) std::sin (juce::MathConstants<double>::pi * (i + 0.5) / size);

        // Keeps the slow ripples of the spectrum (the shape) and drops the fast ones (the notes).
        const double keep = 0.0016 * sampleRate;
        lifter.assign ((size_t) size, 0.0f);
        for (int i = 0; i <= size / 2; ++i)
        {
            const double t = i / keep;
            const float v = t >= 1.5 ? 0.0f : t <= 0.5 ? 1.0f : (float) (0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * (t - 0.5)));
            lifter[(size_t) i] = v;
            if (i > 0) lifter[(size_t) (size - i)] = v;
        }
        for (auto* v : { &input, &output, &frame, &spectrum, &scratch, &ripples }) v->assign ((size_t) size, {});
        level.assign ((size_t) (size / 2 + 2), 0.0f);
        shape = level;
        gain = level;
        mix.prepare (sampleRate, 0.015);
        amount.prepare (sampleRate / hop, 0.03);
        reset();
    }

    void reset()
    {
        std::fill (input.begin(), input.end(), Pair {});
        std::fill (output.begin(), output.end(), Pair {});
        at = 0;
        heard = 0;
        amount.snap();
        mix.target = amount.target == 0.0f ? 0.0f : 1.0f;
        mix.snap();
        working = mix.value > 0.0f;
        if (working) heard = size;
    }

    void setAmount (float newAmount) { amount.target = std::abs (newAmount) < 0.004f ? 0.0f : newAmount; }
    int latency() const { return size; }
    bool isWorking() const { return working || amount.target != 0.0f; }

    // `plain` is the echo as it is; `ahead` is the same sound `latency` samples early.
    void process (float (&plain)[2], const float (&ahead)[2])
    {
        if (! isWorking())
        {
            heard = 0;
            return;
        }
        if (! working)                              // just switched on: start from a clean slate
        {
            working = true;
            heard = 0;
            at = 0;
            std::fill (input.begin(), input.end(), Pair {});
            std::fill (output.begin(), output.end(), Pair {});
            amount.value = amount.target;
        }

        const auto i = (size_t) at;
        const Pair done = output[i];
        output[i] = {};
        input[i] = { ahead[0], ahead[1] };
        at = (at + 1) & (size - 1);
        if (at % hop == 0)
            piece();

        heard = juce::jmin (heard + 1, 2 * size);
        mix.target = amount.target != 0.0f && heard >= 2 * size ? 1.0f : 0.0f;
        const float m = mix.next();
        plain[0] += m * (done.real() - plain[0]);
        plain[1] += m * (done.imag() - plain[1]);
        if (amount.target == 0.0f && m == 0.0f)
            working = false;
    }

private:
    using Pair = juce::dsp::Complex<float>;         // left and right travel together as one

    void piece()
    {
        if (amount.target != 0.0f)                  // on the way to the middle, hold still and fade out
            amount.next();
        const float ratio = std::pow (2.0f, amount.value * semitones / 12.0f);

        for (int i = 0; i < size; ++i)
            frame[(size_t) i] = window[(size_t) i] * input[(size_t) ((at + i) & (size - 1))];
        fft->perform (frame.data(), spectrum.data(), false);

        const int half = size / 2;
        float loudest = 0.0f;
        for (int k = 0; k <= half; ++k)
        {
            level[(size_t) k] = std::norm (spectrum[(size_t) k]) + std::norm (spectrum[(size_t) ((size - k) & (size - 1))]);
            loudest = juce::jmax (loudest, level[(size_t) k]);
        }
        if (loudest < 1.0e-12f)
            return;                                 // silence

        // The shape hugs the tops of the harmonics: smooth, lift to the peaks, smooth again.
        const float ground = loudest * 1.0e-8f;
        for (int k = 0; k <= half; ++k)
            level[(size_t) k] = 0.5f * std::log (level[(size_t) k] + ground);
        shape = level;
        for (int pass = 0; pass < 3; ++pass)
        {
            for (int k = 0; k <= half; ++k)
                if (pass > 0) shape[(size_t) k] = juce::jmax (shape[(size_t) k], level[(size_t) k]);
            for (int k = 0; k < size; ++k)
                scratch[(size_t) k] = { shape[(size_t) juce::jmin (k, size - k)], 0.0f };
            fft->perform (scratch.data(), ripples.data(), true);
            for (int k = 0; k < size; ++k)
                ripples[(size_t) k] *= lifter[(size_t) k];
            fft->perform (ripples.data(), scratch.data(), false);
            for (int k = 0; k <= half; ++k)
                shape[(size_t) k] = scratch[(size_t) k].real();
        }

        double before = 1.0e-20, after = 1.0e-20;
        for (int k = 0; k <= half; ++k)
        {
            const float from = juce::jmin ((float) k / ratio, (float) half - 0.001f);
            const int whole = (int) from;
            const float wanted = shape[(size_t) whole] + (from - (float) whole) * (shape[(size_t) whole + (whole < half ? 1 : 0)] - shape[(size_t) whole]);
            const float g = std::exp (juce::jlimit (-3.5f, 2.5f, wanted - shape[(size_t) k]));
            gain[(size_t) k] = g;
            const double power = std::norm (spectrum[(size_t) k]) + std::norm (spectrum[(size_t) ((size - k) & (size - 1))]);
            before += power;
            after += power * g * g;
        }
        const float hold = (float) std::sqrt (juce::jlimit (0.1, 10.0, before / after));

        for (int k = 0; k < size; ++k)
            spectrum[(size_t) k] *= hold * gain[(size_t) juce::jmin (k, size - k)];
        fft->perform (spectrum.data(), frame.data(), true);
        for (int i = 0; i < size; ++i)
            output[(size_t) ((at + i) & (size - 1))] += 0.5f * window[(size_t) i] * frame[(size_t) i];
    }

    std::unique_ptr<juce::dsp::FFT> fft;
    int size = 2048, hop = 512, at = 0, heard = 0;
    bool working = false;
    std::vector<float> window, lifter, level, shape, gain;
    std::vector<Pair> input, output, frame, spectrum, scratch, ripples;
    Smooth mix, amount;
};
