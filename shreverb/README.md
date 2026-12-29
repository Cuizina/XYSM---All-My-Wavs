# Sh'Reverb

Three reverbs in one, by All My Wavs. Part of the effects rack. AU + VST3 for Mac, VST3 for Windows. Works in Logic Pro
and Ableton Live.

| Tab | What it is | Size |
| --- | --- | --- |
| Shadow | A short plate that stays right beside the sound. Vocals and drums. | 0.1 to 1.2 s |
| Shade | A lush, slowly moving hall. Almost anything. | 0.6 to 6 s |
| Sheen | A very long reverb that glows an octave higher. Pads, guitars, big moments. | 2 to 20 s |

The dot on a tab turns that reverb on. All three can play at once, side by side.

| Control | What it does | What you see |
| --- | --- | --- |
| Size | How long the reverb lasts | How long the shadow is, on the same scale on every tab |
| Sheen (Sheen only) | How much climbs an octave higher, over and over | The colored light inside the shadow |
| Color | Warm is darker and fuller, cold is brighter and thinner | The background goes from warm to cold |
| Duck Dry | Turns the reverb down while the dry sound plays. Sheen can also duck under the other two reverbs. | The shadow fades |
| Move | How much the reverb drifts and swirls | The shadow sways |
| Drone (Sheen only) | Holds what is ringing until it's clicked again | |
| Presence | Brings the reverb closer: evens it out, adds clarity, takes out mud, and on Shadow makes the first bounces stronger | |
| Mix | How loud this reverb is. The dry sound never changes. | The shadow goes from faint to solid |
| Dry | Turns the dry sound off, for use on a send | |

Each tab has its own 13 presets, and picking one leaves the other tabs alone.

There is no sidechain button. Pick a track in the host's side chain menu and Duck follows that instead of the dry sound.

## How it sounds the way it does
- **Shadow starts dense.** A real plate has no first echoes to pick out, and its highs arrive before its lows. A chain of
  allpasses does the same here, so words and hits get a tail instead of an echo.
- **Shade moves.** Every line of the reverb drifts by a few cents, each at its own pace, so nothing rings and long
  tails stay alive. Lows last a little longer than mids, highs fade first.
- **Sheen feeds itself.** The tail goes through an octave-up made of short overlapping grains and back into the start of the
  reverb. Each trip climbs another octave and gets softer and more blurred, which is where the sparkle comes from.
- **The length on the knob is the real one**, to 60 dB down, at every sample rate.
- **Duck is quick**: down in about 4 ms, back within a few hundredths of a second, 30 dB at most.
- **Presence comes before Duck**, so evening the tail out never fights with it, and the loudness stays about the same.
- **The dry sound is never touched.** With every reverb off, what goes in comes out bit for bit. There is no delay.
- **No track picked for the sidechain?** A plug-in can't ask the host. Some send silence, Logic sends the track itself. So any
  sound there counts as a track, and only half a minute of complete silence while playing brings Duck back to the dry sound.

## Install
See `INSTALL-MAC.txt` and `INSTALL-WINDOWS.txt` (included in each download).

## Build
GitHub Actions (`.github/workflows/shreverb.yml`) builds every push that touches this folder. Download
"ShReverb-Mac-..." or "ShReverb-Windows" from the run's Artifacts section.

Locally (CMake 3.22+, JUCE is fetched automatically):

```
cmake -S shreverb -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Add `-DSHREVERB_TESTS=ON` and build `ShReverbTests` for the offline checks. Run it alone for the sound, or with a folder
name to draw the window into that folder.

Lettering is Montserrat (SIL Open Font License, `Resources/Montserrat-OFL.txt`). JUCE is used
under its AGPLv3 / JUCE licence terms; check the JUCE licence before selling the plug-in.
