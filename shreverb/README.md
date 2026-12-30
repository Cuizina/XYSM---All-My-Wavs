# Sh'Reverb

Three reverbs in one, by All My Wavs. Part of the effects rack. AU + VST3 for Mac, VST3 for Windows. Works in Logic Pro
and Ableton Live.

| Tab | What it is | Size |
| --- | --- | --- |
| Shadow | A short plate that stays right beside the sound. Vocals and drums. | 0.1 to 1.8 s |
| Shade | A lush, slowly moving hall. Almost anything. | 0.6 to 15 s |
| Sheen | A very long reverb that glows an octave higher. Pads, guitars, big moments. | 2 to 30 s |

The dot on a tab turns that reverb on. All three can play at once, side by side.

| Control | What it does |
| --- | --- |
| Size | How long the reverb lasts |
| Delay | How long the reverb waits before it starts, up to 500 ms |
| Sheen (Sheen only) | How much climbs an octave higher, over and over |
| Color | Left is cold: darker and fuller. Right is warm: brighter and thinner |
| Duck Dry | Turns the reverb down while the dry sound plays. Sheen can also duck under the other two reverbs. |
| Move | How much the reverb drifts and swirls |
| Presence | Brings the reverb closer: evens it out, adds clarity, takes out mud, and on Shadow makes the first bounces stronger |
| Width | Moves the reverb out to the sides, as loud as before and without falling apart in mono. 0% is its normal width. |
| Mix | From dry to reverb: 80% leaves 20% of the dry sound, 100% leaves none. With several reverbs on, the highest Mix decides. |
| Dry | Turns the dry sound off, for use on a send |

Something is hidden in it. The window shows it to whoever finds the code.

Each tab has its own 13 presets, and picking one leaves the other tabs alone.

There is no sidechain: Duck follows the dry sound, and on Sheen the other two reverbs too.

## How it sounds the way it does
- **Shadow starts dense.** A real plate has no first echoes to pick out, and its highs arrive before its lows. A chain of
  allpasses does the same here, so words and hits get a tail instead of an echo.
- **Shade moves.** Every line of the reverb drifts by a few cents, each at its own pace, so nothing rings and long
  tails stay alive. Lows last a little longer than mids, highs fade first.
- **Sheen feeds itself.** The tail goes through an octave-up made of short overlapping grains and back into the start of the
  reverb. Each trip climbs another octave and gets softer and more blurred, which is where the sparkle comes from.
- **The length on the knob is the real one**, to 60 dB down, at every sample rate.
- **Duck makes room for new sounds, not for everything**: a word or a hit pushes the reverb down 24 dB within a few
  milliseconds and it's back about a tenth of a second later. Under a sound that just keeps going it only sits 7 dB lower,
  so at 100% you still hear it.
- **Presence comes before Duck**, so evening the tail out never fights with it, and the loudness stays about the same.
- **Width is not just louder sides.** A reverb's left and right already have nothing in common, and turning the sides up
  further makes both ears hear the same thing, one of them upside down. Here each small piece of the reverb is moved out to
  the side it leans to, in 16 bands, and only the low mids, which speakers blur together, get more side than middle.
- **Every reverb hears only the dry sound**, never another reverb.
- **The dry sound is only turned down, never colored.** With every reverb off, what goes in comes out bit for bit, with no
  latency.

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
