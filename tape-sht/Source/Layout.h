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
    inline constexpr float reelRadius = 196.0f, reelTop = 279.0f;

    // The tape machine's window pictures (window.jpg, shine.jpg) start here, at
    // twice the size of the panel. reels.jpg is at twice the size too.
    inline constexpr float windowX = 388.0f, windowY = 240.0f, windowDetail = 2.0f;

    // What the tape machine component covers, and the part of it that moves.
    struct Area { float x, y, w, h; };
    inline constexpr Area machine { 392.0f, 244.0f, 896.0f, 566.0f };
    inline constexpr Area moving  { 428.0f, 276.0f, 822.0f, 484.0f };

    inline constexpr Area presetBar { 112.0f, 842.0f, 348.0f, 46.0f };

    // Aggression: first and last mark on the slot, and the handle picture.
    inline constexpr float slotX0 = 664.1f, slotX1 = 1014.7f, slotY = 857.5f;
    inline constexpr float handleX = 27.0f, handleY = 40.5f;     // centre inside slider.png
    inline constexpr float handleScale = 0.86f;

    inline constexpr Area modeWords[3] = { { 1332, 652, 72, 34 }, { 1408, 658, 76, 32 }, { 1490, 652, 66, 34 } };
}
