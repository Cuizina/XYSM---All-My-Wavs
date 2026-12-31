# Tape Sht

Tape audio effect plug-in by All My Wavs. AU + VST3 for Mac, VST3 for Windows.
Works in Logic Pro and Ableton Live.

| Control | Light | What it does |
| --- | --- | --- |
| Warm | red | Velvety saturation and up to 2:1 compression, plus a little clean low-end weight (tape head bump). |
| Color | deep blue / neon turquoise | Tone, dark (blue) to bright (turquoise). Neutral in the middle. Adds a very light touch of saturation at the ends. |
| Rust | orange | Gritty, aggressive distortion that also wears off the top end and makes the level sag, like an old cassette. No hiss. |
| Wobble | yellow | Wow and flutter, moving 50% faster at full. No saturation. Mono: both sides together. Stereo: slightly apart. Wide: opposite directions. |
| Punch | slider | Transient shaper: more attack and punch. No saturation. |

Signal order: Punch > Warm > Rust > Color > Wobble.

- Nothing under 150 Hz is saturated: the lows pass straight through.
- All curves are smooth and run at 4x oversampling.
- Warm and Rust hold their loudness as they are turned up.
- With everything at zero, the output is the input, sample for sample.
- The reels and rollers turn with the tape, each in the direction it pulls them, only while the song plays, and only that part of the window is redrawn.

The title takes on the ring colours of the knobs that are up: Warm colours the first
letters, then Color, Rust and Wobble, each fading into the next.

## Presets
Top centre: arrows step, the name opens the list. No Sht (clean start), Smooth Sht
(vocals), Hit Sht (drums), Fat Sht (bass and 808s), Sticky Sht (glue a full mix),
Wide Azz Sht (guitars and synths), Dusty Sht (lo-fi keys and beats), Seasick Sht
(warped and wavy), Dumpster Sht (totally trashed). They live in `Source/PluginProcessor.h`.

## Artwork
`tools/design.png` is the original design. `tools/enlarge.py` made it
twice the size; the knobs, slider handle, reels and tape are drawn by the script below. `tools/prepare-art.py` cuts it into the
moving layers in `Resources/`, and `tools/new-layout.py`, run once straight after it, moves them into
the current layout and sets the words in `tools/Roboto-Regular.ttf` (Apache License 2.0).
`ThirdParty/pl_mpeg.h` (MIT licence, notice inside) unpacks the short clips.

## Install
See `INSTALL-MAC.txt` and `INSTALL-WINDOWS.txt` (included in each download).

## Build
Builds run on GitHub Actions (`.github/workflows/tape-sht.yml`) for every push
that touches `tape-sht/`. Download "Tape-Sht-Mac" or "Tape-Sht-Windows" from the
run's Artifacts section.

Locally (CMake 3.22+, JUCE is fetched automatically):

```
cmake -S tape-sht -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Add `-DTAPE_SHT_TESTS=ON` and build `TapeShtTests` for the offline sound, CPU and
picture checks. Run it with a folder name, and `film` after it for animation frames.

JUCE is used under its AGPLv3 / JUCE licence terms; check the JUCE licence
before selling the plug-in.
