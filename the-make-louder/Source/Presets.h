#pragma once

#include <iterator>

// A preset picks the panels, their character and Protect 808, and starts Inflate's amount and both
// gains at zero, so how much is always dialled in by ear. Input, output, ceilings and order stay as they are.
struct Preset
{
    const char *name, *style;
    bool inflateOn, clipOn, limitOn, protect;
    float thick, hard, punchy;
};

inline constexpr Preset presets[] = {
    { "Full Send",       "Hard EDM",          true,  true,  true,  false, 0.90f, 0.95f, 0.90f },
    { "Main Stage",      "EDM",               true,  true,  true,  false, 0.60f, 0.70f, 0.65f },
    { "Sunset Set",      "Soft EDM",          true,  true,  true,  false, 0.35f, 0.35f, 0.30f },
    { "Protect the 808", "Hip hop",           true,  true,  true,  true,  0.60f, 0.75f, 0.60f },
    { "No Cap",          "Clip + Limit",      false, true,  true,  false, 0.50f, 0.70f, 0.60f },
    { "Chop Shop",       "Just Clip",         false, true,  false, false, 0.50f, 0.80f, 0.50f },
    { "Glass Ceiling",   "Just Limit",        false, false, true,  false, 0.50f, 0.70f, 0.40f },
    { "Big Lungs",       "Just Inflate",      true,  false, false, false, 0.50f, 0.70f, 0.50f },
    { "Soft Launch",     "Singer-songwriter", true,  true,  true,  false, 0.10f, 0.10f, 0.10f },
    { "Campfire",        "Folk, acoustic",    true,  false, true,  false, 0.00f, 0.70f, 0.00f } };
inline constexpr int presetCount = (int) std::size (presets);
