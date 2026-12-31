#pragma once

// Where things sit on the design (1678 x 937 "panel pixels"). The pictures are bigger:
// artDetail times for panel.jpg, rings.jpg and title.png.
//
// tools/prepare-art.py and then tools/new-layout.py make the pictures to match. The first
// one works with version 1.3's places, the second moves everything to the ones below.
namespace Layout
{
    struct Spot { float x, y; };
    struct Area { float x, y, w, h; };

    inline constexpr float artDetail = 2.0f;

    // Only the metal panel is shown, edge to edge: no rails, rim or background.
    inline constexpr float viewX = 69.0f, viewY = 34.0f, viewW = 1544.0f, viewH = 892.0f;

    // In this order everywhere: Warm, Color, Rust, Wobble.
    inline constexpr int numKnobs = 4;
    inline constexpr Spot  ringCentre[numKnobs] = { { 235.4f, 283.7f }, { 234.6f, 561.8f }, { 1442.6f, 283.3f }, { 1443.4f, 560.3f } };
    inline constexpr float ringRadius[numKnobs] = { 84.2f, 85.7f, 84.2f, 85.2f };
    inline constexpr Spot  capCentre[numKnobs]  = { { 229.5f, 281.0f }, { 230.0f, 561.5f }, { 1450.0f, 281.5f }, { 1450.5f, 561.5f } };
    inline constexpr int   ringCrop = 240;
    inline constexpr float capRadius = 68.5f;                    // with the grips round it
    inline constexpr float capCell = 144.0f, capDetail = 3.0f;   // each square in caps.jpg

    // The Radio: a picture of the corner with its words and two half-size knobs on it.
    inline constexpr Area  radio { 118.0f, 728.0f, 256.0f, 198.0f };
    inline constexpr Spot  radioCentre[2] = { { 180.0f, 825.0f }, { 292.0f, 825.0f } };     // Mix, Filter
    inline constexpr float radioSize = 0.5f;

    inline constexpr float reelRadius = 196.0f, reelTop = 279.0f;

    // The tape machine is drawn smaller than its pictures, round this point. All its numbers
    // here are the full-size ones.
    inline constexpr float machineSize = 0.9025f;
    inline constexpr Spot  machineMiddle { 840.5f, 526.25f };

    // The tape runs left to right at one speed, and everything it touches turns with
    // it. tapeRadius is where the tape sits; direction is -1 for anticlockwise (the
    // tape passes underneath, or the reel turns as on a real deck) and +1 for
    // clockwise (the tape passes over the top).
    struct Turning { float x, y, radius, tapeRadius, direction; };
    inline constexpr int numReels = 2, numTurning = 8;
    inline constexpr Turning turning[numTurning] = {
        { 629.0f,  409.4f, reelRadius, 147.0f, -1.0f },     // supply reel
        { 1046.0f, 409.4f, reelRadius, 122.0f, -1.0f },     // take-up reel
        { 537.5f,  664.0f, 17.0f, 21.0f, -1.0f },           // tension roller
        { 614.0f,  656.0f, 21.5f, 26.0f,  1.0f },           // guide
        { 696.5f,  715.0f, 35.5f, 38.5f, -1.0f },           // rubber wheel
        { 980.5f,  715.0f, 37.0f, 40.5f, -1.0f },           // rubber wheel
        { 1062.0f, 660.0f, 22.0f, 26.0f,  1.0f },           // guide
        { 1140.5f, 663.5f, 16.0f, 20.0f, -1.0f } };         // tension roller
    inline constexpr float tapeSpeed = 330.0f;              // panel pixels a second
    inline constexpr float rollerCell = 80.0f;              // each square in rollers.jpg

    // The tape machine's window pictures (window.jpg, shine.jpg) start here, at
    // twice the size of the panel. reels.jpg is at twice the size too.
    inline constexpr float windowX = 388.0f, windowY = 240.0f, windowDetail = 2.0f;

    // What the tape machine component covers, and the part of it that moves.
    inline constexpr Area machine { 392.0f, 244.0f, 896.0f, 566.0f };
    inline constexpr Area moving  { 428.0f, 276.0f, 822.0f, 484.0f };

    inline constexpr Area title { 512.0f, 76.0f, 640.0f, 176.0f };     // title.png
    inline constexpr Area presetBar { 667.0f, 45.0f, 348.0f, 40.0f };

    // Punch: first and last mark on the slot, and the handle in slider.jpg.
    inline constexpr float slotX0 = 664.1f, slotX1 = 1014.7f, slotY = 843.5f;
    inline constexpr float handleW = 38.0f, handleH = 64.0f, handleCorner = 9.5f;
    inline constexpr float handleCellW = 44.0f, handleCellH = 72.0f, handleDetail = 4.0f;

    inline constexpr Area slider { slotX0 - 40.0f, 801.0f, slotX1 - slotX0 + 80.0f, 84.0f };

    inline constexpr Area modeWords[3] = { { 1334, 666, 72, 31 }, { 1408, 666, 80, 31 }, { 1490, 666, 66, 31 } };
}
