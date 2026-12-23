#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"
#include "Layout.h"

// The blue ghosts behind the main one show what the echo is doing:
//   Wet       fades them in from nothing,
//   Feedback  brings them in one by one behind the nearest,
//   Reverb    softens their edges, then turns them into smoke.
// The smoke is made ahead of time in steps (tools/ghosts.py) and faded between, so
// drawing it is only adding pictures together, and only when one of the three moves.
class GhostTrail
{
public:
    static constexpr int numGhosts = 4, numSteps = 7;

    struct Look
    {
        float wet = 0, feedback = 0, reverb = 0;
        bool operator== (const Look& o) const { return wet == o.wet && feedback == o.feedback && reverb == o.reverb; }
        bool operator!= (const Look& o) const { return ! operator== (o); }

        // A little of the way to `goal`, so jumps such as a new preset glide.
        Look towards (const Look& goal) const
        {
            auto move = [] (float from, float to) { return std::abs (to - from) < 0.004f ? to : from + 0.45f * (to - from); };
            return { move (wet, goal.wet), move (feedback, goal.feedback), move (reverb, goal.reverb) };
        }
    };

    // How brightly each ghost shows, nearest first.
    static float brightness (int ghost, const Look& look)
    {
        static constexpr float from[] = { -1.0f, 0.0f, 0.25f, 0.55f }, to[] = { 0.0f, 0.4f, 0.7f, 1.0f };
        const float t = juce::jlimit (0.0f, 1.0f, (look.feedback - from[ghost]) / (to[ghost] - from[ghost]));
        return t * t * (3.0f - 2.0f * t) * (1.0f - juce::square (1.0f - look.wet));
    }

    // `face` is the finished panel at screen resolution, without blue ghosts. Every picture
    // here is ARGB, because the order of the colours in RGB differs between Mac and Windows.
    void prepare (const juce::Image& face, const std::function<juce::Image (const juce::Image&, int, int)>& shrink)
    {
        const float s = (float) face.getWidth() / Layout::width;
        const auto box = juce::Rectangle<float> (Layout::ghostTrail.x, Layout::ghostTrail.y, Layout::ghostTrail.w, Layout::ghostTrail.h);
        area = (box * s).toNearestInt().getIntersection (face.getBounds());
        clean = juce::Image (juce::Image::ARGB, area.getWidth(), area.getHeight(), false, juce::SoftwareImageType());
        copy (face, area.getPosition(), clean);

        const int w = art->ghosts.getWidth() / numGhosts;
        for (int i = 0; i < numGhosts; ++i)
        {
            juce::Image one (juce::Image::ARGB, w, art->ghosts.getHeight(), false, juce::SoftwareImageType());
            copy (art->ghosts, { i * w, 0 }, one);
            sharp[i] = shrink (one, area.getWidth(), area.getHeight()).convertedToFormat (juce::Image::ARGB);
        }
    }

    // Paints the ghosts into `face`, over the clean panel.
    void draw (juce::Image& face, const Look& look)
    {
        // Which two steps of smoke to fade between. Step 0 is the sharp picture.
        static constexpr float steps[numSteps + 1] = { 0.0f, 0.12f, 0.25f, 0.40f, 0.55f, 0.70f, 0.85f, 1.0f };
        int step = 0;
        while (step < numSteps - 1 && look.reverb >= steps[step + 1])
            ++step;
        const float next = juce::jlimit (0.0f, 1.0f, (look.reverb - steps[step]) / (steps[step + 1] - steps[step]));

        const int w = area.getWidth(), h = area.getHeight();
        const bool smoky = addSmoke (look, step, next);
        const float sharpness = step == 0 ? 1.0f - next : 0.0f;

        const Pixels from (clean, Pixels::readOnly);
        Pixels to (face, area.getX(), area.getY(), w, h, Pixels::writeOnly);
        std::vector<std::unique_ptr<Pixels>> pictures;
        std::vector<int> strengths;
        for (int i = 0; i < numGhosts; ++i)
            if (const int strength = juce::roundToInt (256.0f * sharpness * brightness (i, look)); strength > 0)
            {
                pictures.push_back (std::make_unique<Pixels> (sharp[i], Pixels::readOnly));
                strengths.push_back (strength);
            }

        // Smoke is soft, so it is kept at half size and stretched while it is added.
        const int sw = smokeWidth(), sh = smokeHeight();
        std::vector<int> column ((size_t) w), part ((size_t) w), line ((size_t) sw * 3), sum ((size_t) w * 3);
        for (int x = 0; x < w; ++x)
        {
            const int at = juce::jlimit (0, (sw - 1) * 256 - 1, (int) (((float) x + 0.5f) * (float) sw / (float) w * 256.0f) - 128);
            column[(size_t) x] = (at >> 8) * 3;
            part[(size_t) x] = at & 255;
        }

        for (int y = 0; y < h; ++y)
        {
            std::fill (sum.begin(), sum.end(), 128);
            for (size_t i = 0; i < pictures.size(); ++i)
            {
                const auto* in = pictures[i]->getLinePointer (y);
                const int strength = strengths[i], stride = pictures[i]->pixelStride;
                for (int x = 0; x < w; ++x)
                    for (int c = 0; c < 3; ++c)
                        sum[(size_t) (x * 3 + c)] += strength * in[x * stride + c];
            }
            if (smoky)
            {
                const int at = juce::jlimit (0, (sh - 1) * 256 - 1, (int) (((float) y + 0.5f) * (float) sh / (float) h * 256.0f) - 128);
                const auto* upper = smoke.data() + (at >> 8) * sw * 3;
                const auto* lower = upper + sw * 3;
                for (size_t i = 0; i < line.size(); ++i)
                    line[i] = (upper[i] * (256 - (at & 255)) + lower[i] * (at & 255)) >> 8;
                for (int x = 0; x < w; ++x)
                {
                    const auto* p = line.data() + column[(size_t) x];
                    const int t = part[(size_t) x];
                    for (int c = 0; c < 3; ++c)
                        sum[(size_t) (x * 3 + c)] += (p[c] * (256 - t) + p[c + 3] * t) >> 8;
                }
            }
            const auto* under = from.getLinePointer (y);
            auto* out = to.getLinePointer (y);
            for (int x = 0; x < w; ++x)
                for (int c = 0; c < 3; ++c)
                    out[x * to.pixelStride + c] = (juce::uint8) juce::jmin (255, under[x * from.pixelStride + c] + (sum[(size_t) (x * 3 + c)] >> 8));
        }
    }

private:
    using Pixels = juce::Image::BitmapData;

    // Loaded once, however many windows are open.
    struct Art
    {
        static juce::Image load (const char* data, int size)
        {
            return juce::SoftwareImageType().convert (juce::ImageFileFormat::loadFrom (data, (size_t) size)).convertedToFormat (juce::Image::ARGB);
        }
        const juce::Image ghosts = load (BinaryData::ghosts_jpg, BinaryData::ghosts_jpgSize);
        const juce::Image smoke = load (BinaryData::smoke_jpg, BinaryData::smoke_jpgSize);
    };

    static void copy (const juce::Image& source, juce::Point<int> from, juce::Image& to)
    {
        const Pixels in (source, from.x, from.y, to.getWidth(), to.getHeight());
        Pixels out (to, Pixels::writeOnly);
        for (int y = 0; y < to.getHeight(); ++y)
            for (int x = 0; x < to.getWidth(); ++x)
                for (int c = 0; c < 4; ++c)
                    out.getLinePointer (y)[x * out.pixelStride + c] = in.getLinePointer (y)[x * in.pixelStride + c];
    }

    int smokeWidth() const { return art->smoke.getWidth() / numSteps; }
    int smokeHeight() const { return art->smoke.getHeight() / numGhosts; }

    // All ghosts' smoke added up, in 256ths. False when there is none.
    bool addSmoke (const Look& look, int step, float next)
    {
        const int w = smokeWidth(), h = smokeHeight();
        smoke.assign ((size_t) (w * h * 3), 0);
        const Pixels in (art->smoke, Pixels::readOnly);
        bool any = false;
        for (int ghost = 0; ghost < numGhosts; ++ghost)
            for (int side = 0; side < 2; ++side)
            {
                const int column = step - 1 + side;
                const int strength = juce::roundToInt (256.0f * brightness (ghost, look) * (side == 0 ? 1.0f - next : next));
                if (column < 0 || strength == 0)
                    continue;
                any = true;
                for (int y = 0; y < h; ++y)
                {
                    const auto* p = in.getPixelPointer (column * w, ghost * h + y);
                    auto* out = smoke.data() + y * w * 3;
                    for (int x = 0; x < w; ++x)
                        for (int c = 0; c < 3; ++c)
                            out[x * 3 + c] += strength * p[x * in.pixelStride + c];
                }
            }
        return any;
    }

    juce::SharedResourcePointer<Art> art;
    juce::Rectangle<int> area;                   // of the face
    juce::Image clean, sharp[numGhosts];
    std::vector<int> smoke;
};
