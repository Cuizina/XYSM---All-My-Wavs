# Ghost Echo

Echo (delay) plug-in by All My Wavs. AU + VST3 for Mac, VST3 for Windows.
Works in Logic Pro and Ableton Live.

| Control | What it does |
| --- | --- |
| Dry / Wet | Level of the original sound and of the echoes. |
| Rhythm | Echo time, locked to the song: 1/16 up to 1/1, plus the dotted and triplet times in between. Changing it fades across, with no pitch swoop. |
| Feedback | How many times the echo repeats. 0% is a single echo. It can't run away. |
| Color | An arch-shaped EQ: both ends gently trimmed, with a wide +3 dB in the middle. Left slides the whole curve down (darker), right slides it up (brighter). Each repeat softens a little more. |
| Bypass | Small button under Color. Lit means Color is off and every repeat is an exact copy. |
| Widen | A chorus that makes a mono echo stereo. The two sides cancel out in mono, so nothing goes missing on a phone speaker. Also takes up to 2 dB off under 600 Hz as it goes up. |
| Reverb | A 2 second vintage-style hall on the echoes. Nothing under 400 Hz goes in, and it has less high end. |
| Sidechain | Turns the wet down while the dry is sounding, and brings it back almost at once when the dry drops. All the way left is off; all the way right dips 26 dB. No routing needed. |
| Presence | Gives the echoes back their punch: mostly 3:1 compression, plus a little rounding of the peaks. Adds no high end, and nothing under 150 Hz is saturated. |

The blue ghosts show the echo: Wet fades them in, Feedback adds them one by one, and Reverb
softens them into smoke. They are only redrawn while one of those moves.

There is also something hidden in the window. No spoilers here; what it opens up is remembered
on that computer, and songs that use it sound the same everywhere.

Signal order: Echo > Color > Presence > Widen > Reverb > Sidechain > Wet.
The dry sound is never processed, and the plug-in adds no delay to the track.

## Presets
Fresh Ghost (clean start), Lead Haunt (lead vocals), Whisper Slap (tight vocal slap),
Ad-Lib Spirit (ad-libs and throws), Dotted Demon (guitars and plucks), Phantom Phone
(thin and bright), Wide Awake (mono synths and keys), Dark Basement (dub echoes),
Afterlife (ambient wash). They live in `Source/PluginProcessor.h`.

## Artwork
`tools/design.png` is the original design and `tools/enlarge.py` made it twice the size.
`tools/prepare-art.py` takes the controls out of the picture and makes one clean knob.
The plug-in draws the lights, pointers, sliders and words itself, so they are sharp at
any size. Positions are in `Source/Layout.h`. Lettering is Montserrat (SIL Open Font
License, `Resources/Montserrat-OFL.txt`).

`Resources/scene.film` is a short silent film in the small format of `Source/SceneFilm.h`.
`tools/make-scene.cpp` makes it from raw frames.

## Install
See `INSTALL-MAC.txt` and `INSTALL-WINDOWS.txt` (included in each download).

## Build
Builds run on GitHub Actions (`.github/workflows/ghost-echo.yml`) for every push that
touches `ghost-echo/`. Download "Ghost-Echo-Mac-..." (any of them) or "Ghost-Echo-Windows" from the run's
Artifacts section.

Locally (CMake 3.22+, JUCE is fetched automatically):

```
cmake -S ghost-echo -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Add `-DGHOST_ECHO_TESTS=ON` and build `GhostEchoTests` for the offline sound, CPU and
picture checks. Run it with a folder name, and `pictures` after it for pictures only,
or `live` to run the real window.

JUCE is used under its AGPLv3 / JUCE licence terms; check the JUCE licence before
selling the plug-in.
