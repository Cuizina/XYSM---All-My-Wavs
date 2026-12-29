#pragma once

#include <iterator>
#include "dsp/Shape.h"

// A preset sets the bands. Input, mix and output stay as they are, and thresholds go back to automatic.
struct Preset
{
    const char *name, *style;
    BandSettings bands[bandCount];
};

namespace PresetParts
{
    // A band on automatic: everything that isn't named here follows from where it sits.
    constexpr BandSettings band (float freq, int kind, float range, float width, int mode = dynamic, float sharp = 0.5f, int channel = stereo)
    { BandSettings b; b.used = true; b.freq = freq; b.kind = kind; b.range = range; b.width = width; b.mode = mode; b.sharp = sharp; b.channel = channel; return b; }
    constexpr BandSettings none (float freq) { BandSettings b; b.freq = freq; return b; }
}

// The place of a band is its color: green, blue, purple, coral, yellow, pink.
inline const Preset presets[] = {
    { "Demud", "Dynamic", { PresetParts::none (90), PresetParts::band (280, bell, -5, 1.5f), PresetParts::none (1800), PresetParts::none (6000), PresetParts::band (170, bell, -3, 1.2f), PresetParts::band (480, bell, -3, 1.2f) } },
    { "Bass Control", "Dynamic", { PresetParts::band (55, lowShelf, -4, 1.8f), PresetParts::band (190, bell, -3, 1.3f), PresetParts::none (1800), PresetParts::none (6000), PresetParts::band (105, bell, -5, 1.2f), PresetParts::none (900) } },
    { "Mid Rescue", "Spectral", { PresetParts::none (90), PresetParts::band (450, bell, -5, 1.8f, spectral, 0.4f), PresetParts::band (2400, bell, -5, 1.8f, spectral, 0.5f), PresetParts::none (6000), PresetParts::none (130), PresetParts::band (1100, bell, -5, 1.8f, spectral, 0.45f) } },
    { "Harsh Vocals", "Both", { PresetParts::none (90), PresetParts::none (255), PresetParts::band (3200, bell, -7, 1.8f, spectral, 0.55f), PresetParts::band (7200, bell, -6, 1.2f), PresetParts::none (130), PresetParts::none (900) } },
    { "Harsh Treble", "Spectral", { PresetParts::none (90), PresetParts::none (255), PresetParts::band (4000, bell, -5, 1.8f, spectral, 0.55f), PresetParts::band (8000, highShelf, -7, 1.8f, spectral, 0.6f), PresetParts::none (130), PresetParts::none (900) } },
    { "Full Range Control", "Dynamic", { PresetParts::band (90, lowShelf, -4, 1.8f), PresetParts::band (255, bell, -4, 1.8f), PresetParts::band (1800, bell, -4, 1.8f), PresetParts::band (6000, highShelf, -4, 1.8f), PresetParts::none (130), PresetParts::none (900) } },
    { "Rescue the Mix", "Both", { PresetParts::band (60, lowShelf, -4, 1.8f), PresetParts::band (300, bell, -4, 1.5f), PresetParts::band (2800, bell, -5, 1.6f, spectral, 0.5f), PresetParts::band (9000, highShelf, -5, 1.8f, spectral, 0.6f), PresetParts::band (130, bell, -4, 1.2f), PresetParts::band (900, bell, -4, 1.6f, spectral, 0.4f) } } };
inline constexpr int presetCount = (int) std::size (presets), startPreset = 5, presetsForOneThing = 5;       // a line in the list after those
