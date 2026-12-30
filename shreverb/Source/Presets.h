#pragma once
#include <array>

// Every reverb has its own list. Picking one only touches that reverb, so they mix and match.
struct Preset
{
    const char *name, *use;
    float seconds, color, duck, move, presence, mix, delay, width;        // color: 0 warm, 1 cold. Delay in seconds, width 1 is natural
    float sheen = 0; bool duckReverbs = false;              // Sheen only
};

inline constexpr int presetCount = 13;
// How a new one opens. Only Shade is on, and everything that adds something starts at 0.
inline constexpr Preset fresh[3] = {
    { "Default", "", 0.5f, 0.5f, 0, 0, 0, 0, 0, 1 },
    { "Default", "", 3.0f, 0.5f, 0, 0, 0, 0.4f, 0, 1 },
    { "Default", "", 8.0f, 0.5f, 0, 0, 0, 0, 0, 1 },
};
inline constexpr std::array<Preset, presetCount> presets[3] = {
    {{  // Shadow.
        { "Vocal Plate",       "the classic, right behind a voice",           0.75f, 0.55f, 0.20f, 0.35f, 0.35f, 0.40f, 0.020f, 1 },
        { "Short Plate",       "a voice that has to stay up front",           0.38f, 0.60f, 0.10f, 0.30f, 0.45f, 0.42f, 0.010f, 1 },
        { "Dark Plate",        "soft and warm, takes the edge off",           0.95f, 0.18f, 0.20f, 0.40f, 0.30f, 0.49f, 0.015f, 1 },
        { "Bright Plate",      "air and shine on a voice",                    0.90f, 0.82f, 0.25f, 0.40f, 0.30f, 0.36f, 0.025f, 1.2f },
        { "Rap Vocal",         "so tight you only notice it when it's off",   0.22f, 0.50f, 0.15f, 0.25f, 0.60f, 0.42f, 0, 0.7f },
        { "Slapback",          "one quick bounce off a hard wall",            0.12f, 0.55f, 0.00f, 0.10f, 0.95f, 0.42f, 0.090f, 0.6f },
        { "Drum Room",         "glues a kit together",                        0.45f, 0.42f, 0.00f, 0.25f, 0.70f, 0.42f, 0, 1 },
        { "Snare Plate",       "a fat tail on snares and claps",              1.05f, 0.62f, 0.10f, 0.30f, 0.60f, 0.46f, 0.010f, 1 },
        { "Tight Room",        "small, dry and close",                        0.18f, 0.40f, 0.00f, 0.20f, 0.50f, 0.46f, 0, 0.8f },
        { "Tile Bathroom",     "hard and bright, sing in the shower",         0.65f, 0.95f, 0.00f, 0.15f, 0.55f, 0.44f, 0, 1 },
        { "Wood Room",         "warm walls for guitars and keys",             0.32f, 0.22f, 0.00f, 0.30f, 0.40f, 0.46f, 0, 1 },
        { "Small Chamber",     "smooth and full, good on anything",           0.60f, 0.38f, 0.10f, 0.45f, 0.25f, 0.42f, 0.005f, 1 },
        { "Ambience",          "just air, you feel it more than hear it",     0.28f, 0.68f, 0.00f, 0.45f, 0.10f, 0.40f, 0, 1.3f },
    }},
    {{  // Shade
        { "Vocal Hall",        "big and smooth behind a voice",               2.1f, 0.48f, 0.45f, 0.45f, 0.30f, 0.38f, 0.030f, 1 },
        { "Lead Vocal",        "opens up between the words",                  1.6f, 0.55f, 0.70f, 0.40f, 0.45f, 0.42f, 0.045f, 1 },
        { "Ballad Vocal",      "long, warm and emotional",                    3.4f, 0.36f, 0.50f, 0.55f, 0.25f, 0.40f, 0.060f, 1 },
        { "Backing Vocals",    "wide, and sits behind the lead",              2.4f, 0.40f, 0.10f, 0.65f, 0.10f, 0.48f, 0, 1.5f },
        { "Warm Hall",         "soft highs, full lows",                       2.3f, 0.22f, 0.25f, 0.45f, 0.20f, 0.44f, 0.020f, 1 },
        { "Concert Hall",      "a real stage with real distance",             2.8f, 0.52f, 0.20f, 0.40f, 0.20f, 0.42f, 0.035f, 1.1f },
        { "Bright Hall",       "lush and open",                               2.6f, 0.80f, 0.30f, 0.60f, 0.20f, 0.36f, 0.020f, 1.2f },
        { "Dark Hall",         "deep and moody",                              3.8f, 0.10f, 0.30f, 0.50f, 0.20f, 0.48f, 0.025f, 1 },
        { "Chamber",           "dense and even",                              1.3f, 0.45f, 0.20f, 0.30f, 0.35f, 0.42f, 0.010f, 1 },
        { "Studio Room",       "a good live room",                            0.7f, 0.46f, 0.00f, 0.25f, 0.45f, 0.44f, 0, 1 },
        { "Drum Hall",         "huge drums that stay punchy",                 1.5f, 0.55f, 0.45f, 0.30f, 0.65f, 0.40f, 0.012f, 1.1f },
        { "Church",            "stone walls and a high ceiling",              5.0f, 0.42f, 0.30f, 0.40f, 0.15f, 0.42f, 0.050f, 1.2f },
        { "80s Hall",          "glossy, chorused and wide",                   2.0f, 0.70f, 0.25f, 0.90f, 0.35f, 0.42f, 0.040f, 1.5f },
    }},
    {{  // Sheen
        { "Cathedral",         "endless stone, with a little light",          7.5f, 0.50f, 0.35f, 0.40f, 0.20f, 0.42f, 0.040f, 1.1f, 0.25f, false },
        { "Vocal Halo",        "glows around a voice, waits its turn",        5.0f, 0.60f, 0.75f, 0.45f, 0.30f, 0.38f, 0.080f, 1.2f, 0.45f, true },
        { "Angel Choir",       "every note becomes a choir",                  9.0f, 0.64f, 0.35f, 0.60f, 0.25f, 0.46f, 0, 1.4f, 0.80f, false },
        { "Soft Shimmer",      "a gentle glow on top",                        5.5f, 0.45f, 0.40f, 0.45f, 0.15f, 0.40f, 0.020f, 1, 0.35f, false },
        { "Bright Shimmer",    "all sparkle",                                 7.0f, 0.90f, 0.40f, 0.50f, 0.20f, 0.38f, 0.020f, 1.2f, 0.75f, false },
        { "Frozen Lake",       "cold, still and wide",                        12.0f, 1.00f, 0.30f, 0.15f, 0.15f, 0.42f, 0, 1.5f, 0.50f, false },
        { "Northern Lights",   "slow colors moving overhead",                 13.0f, 0.76f, 0.35f, 0.90f, 0.20f, 0.44f, 0, 1.5f, 0.70f, false },
        { "Deep Space",        "dark and very far away",                      24.0f, 0.12f, 0.30f, 0.70f, 0.15f, 0.48f, 0.120f, 1.3f, 0.40f, false },
        { "Endless Pad",       "one chord lasts the whole verse",             30.0f, 0.42f, 0.20f, 0.65f, 0.35f, 0.50f, 0, 1.3f, 0.55f, false },
        { "Guitar Clouds",     "swells for clean guitars",                    8.0f, 0.55f, 0.55f, 0.55f, 0.25f, 0.46f, 0.060f, 1.3f, 0.60f, false },
        { "Piano Dream",       "warm haze behind the keys",                   6.0f, 0.34f, 0.45f, 0.40f, 0.20f, 0.40f, 0.040f, 1, 0.40f, false },
        { "Long Hall",         "no octaves, just size",                       10.0f, 0.46f, 0.35f, 0.45f, 0.20f, 0.42f, 0.050f, 1.1f, 0.00f, false },
        { "Heaven",            "everything all the way up",                   16.0f, 0.70f, 0.45f, 0.75f, 0.30f, 0.50f, 0, 1.6f, 1.00f, true },
    }},
};
