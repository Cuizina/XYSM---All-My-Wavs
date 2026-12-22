#pragma once

// Where things sit on the artwork, in pixels of Resources/panel.png (1678 x 937).
// tools/prepare-art.py uses the same numbers.
namespace Layout
{
    struct Spot { float x, y; };

    // The dark frame around the panel is not shown.
    inline constexpr float viewX = 41.0f, viewY = 26.0f, viewW = 1598.0f, viewH = 909.0f;

    // In this order everywhere: Warm, Color, Rust, Wobble.
    inline constexpr int numKnobs = 4;
    inline constexpr Spot  ringCentre[numKnobs] = { { 235.4f, 297.7f }, { 234.6f, 575.8f }, { 1442.6f, 297.3f }, { 1443.4f, 574.3f } };
    inline constexpr float ringRadius[numKnobs] = { 84.2f, 85.7f, 84.2f, 85.2f };
    inline constexpr Spot  capCentre[numKnobs]  = { { 229.5f, 295.0f }, { 230.0f, 575.5f }, { 1450.0f, 295.5f }, { 1450.5f, 575.5f } };
    inline constexpr int   ringCrop = 240;
    inline constexpr int   capRadius = 59;

    inline constexpr Spot reelCentre[2] = { { 629.0f, 409.4f }, { 1046.0f, 409.4f } };
    inline constexpr int  reelRadius = 196, reelTop = 279;

    // The part of the panel that moves while the tape runs.
    inline constexpr int windowX = 430, windowY = 274, windowW = 818, windowH = 412;

    // Aggression: first and last mark on the slot, and the handle picture.
    inline constexpr float slotX0 = 664.1f, slotX1 = 1014.7f, slotY = 857.5f;
    inline constexpr float handleX = 27.0f, handleY = 40.5f;     // centre inside slider.png
    inline constexpr float handleScale = 0.86f;

    struct Word { float x, y, w, h; };
    inline constexpr Word modeWords[3] = { { 1332, 652, 72, 34 }, { 1408, 658, 76, 32 }, { 1490, 652, 66, 34 } };
}
