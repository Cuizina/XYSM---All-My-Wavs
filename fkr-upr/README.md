# Fkr Upr

Audio effect plug-in by All My Wavs: takes a clean sound and makes it dirty.
AU + VST3 for Mac, VST3 for Windows. Works in Logic Pro and Ableton Live.

| Knob | Colour | What it does |
| --- | --- | --- |
| Layers | magenta | Six slightly detuned, slightly late copies spread across the stereo field. They get louder than the dry sound as the knob rises (choir-style thickening). |
| Drive | baby blue | Warm, lopsided tube saturation that turns into firmer, gritty clipping toward the top. 4x oversampled, level-compensated. |
| Width | neon green | Mid/side widener: lifts the side above ~160 Hz and adds a decorrelated "stereoize" signal to the side only. The mono sum never changes. |

Signal order: Layers > Drive > Width. All knobs at 0 is clean.

The face is the original artwork (`Resources/design.png`). As a knob turns, its
ring lights up in its colour and the spray-paint logo above it takes on that
colour, blending where zones meet.

## Install
See `INSTALL-MAC.txt` and `INSTALL-WINDOWS.txt` (included in each download).

## Build
Builds run on GitHub Actions (`.github/workflows/fkr-upr.yml`) for every push
that touches `fkr-upr/`. Download "Fkr-Upr-Mac" or "Fkr-Upr-Windows" from the
run's Artifacts section.

Locally (CMake 3.22+, JUCE is fetched automatically):

```
cmake -S fkr-upr -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Add `-DFKR_UPR_TESTS=ON` and build `FkrUprTests` for the offline sound and
picture checks.

JUCE is used under its AGPLv3 / JUCE licence terms; check the JUCE licence
before selling the plug-in.
