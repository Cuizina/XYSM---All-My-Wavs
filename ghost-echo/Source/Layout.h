#pragma once

// Where things sit on the design (1536 x 1024 "design pixels"), measured from it.
namespace Layout
{
    struct Area { float x, y, w, h; };

    inline constexpr float width = 1536.0f, height = 1024.0f;

    // size 1: the metal is 217 across and the ticks reach 246 across.
    // labelY is the middle of the word above it.
    struct Knob { float x, y, size, labelY, labelHeight, labelWidth; };
    enum KnobIndex { color, reverb, widener, feedback, presence, numKnobs };
    inline constexpr Knob knobs[numKnobs] = {
        { 194.2f,  734.0f, 0.88f, 582.5f, 22.0f, 129.0f },
        { 1344.5f, 346.0f, 0.88f, 194.5f, 22.0f, 145.0f },
        { 1344.5f, 734.0f, 0.88f, 582.5f, 22.0f, 125.0f },
        { 439.6f,  896.5f, 0.476f, 813.0f, 14.0f, 119.0f },
        { 1099.7f, 896.5f, 0.476f, 813.0f, 14.0f, 117.0f } };

    // The pointer and the light both run from 7 o'clock to 5 o'clock.
    inline constexpr float sweep = 140.0f;              // degrees each side of the top
    inline constexpr int   ticksEachSide = 7;
    inline constexpr float tickInner = 113.2f, tickOuter = 122.6f, tickWidth = 3.3f;
    inline constexpr float ringRadius = 101.8f, ringWidth = 5.6f;
    inline constexpr float pointerInner = 39.5f, pointerOuter = 74.5f, pointerWidth = 6.6f;
    inline constexpr float knobPicture = 250.0f;        // what knob.png covers

    // Dry and Wet
    inline constexpr float faderX[2] = { 117.0f, 273.4f };
    inline constexpr float faderTop = 250.0f, faderBottom = 397.6f;     // middle of the handle at 100% and 0%
    inline constexpr float faderLabelY = 209.6f, faderLabelHeight = 18.5f;
    inline constexpr float faderLabelWidth[2] = { 58.0f, 63.5f };

    inline constexpr Area rhythmBox { 107.8f, 446.6f, 175.8f, 53.0f };
    inline constexpr Area bypassButton { 156.2f, 838.0f, 76.0f, 25.0f };      // in the gap under Color
    inline constexpr Area presetBar { 613.7f, 901.0f, 312.0f, 42.0f };
}
