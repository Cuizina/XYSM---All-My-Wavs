# The Lowkey Louderer

Upward compressor with a safe limiter behind it, by All My Wavs. The second plug-in of the
mastering chain, next to The Make 'Er Louderer. AU + VST3 for Mac, VST3 for Windows. Works in
Logic Pro and Ableton Live.

| Control | What it does |
| --- | --- |
| Input | Level into Lift, up or down 18 dB. |
| Lift, Amount | How much the quietest parts are raised, up to 12 dB. The louder something is, the less it is raised. Full-scale peaks stay where they are. |
| Limit, Gain | Level into Limit, up to +12 dB. It makes everything louder against the line, and never clips. Off with Limit. |
| Limit, ceiling | The line on the graph. True peaks stay under it. |
| Soft to Hard | The character of both panels, centered between the graphs. Soft: the lift comes back slowly after a hit, and Limit starts easing in 2 dB before the line and lets go in about 90 ms. Hard: the lift comes back about six times as quickly, so more detail comes up between hits, and Limit waits for the line and lets go in about 30 ms. Neither adds harmonics or clips. |
| Output | Level after Limit, down only (to -18 dB). |
| Peak meter, beside Output | The true peaks that leave the plug-in, down to -18 dB. The white line and the number are the highest so far. The light on top turns red when a peak goes over 0 dB. It stays red until you click the meter or start the song again. |
| Power buttons | Take one panel out. |
| Click a name | Puts that graph away or brings it back. The panel keeps working. |
| Click the edge of a graph | Takes the space of the graph that is put away. |
| Drag the edge between the graphs | Widens one, narrows the other. Double-click for equal widths. |
| Drag the scale on the left of a graph up or down | Makes the wave longer, up to 4x. Double-click for normal length. |
| dB louder | How much louder the sound is than it came in, over the last three seconds. Input and output don't count. |

New sound comes in on the right of the graphs and moves to the left. Lift's graph is only the sound
itself: lifted parts are simply taller. Limit's shows from the top how far the level is held back.

## How it sounds the way it does
- **Four ranges that add up to exactly the sound that came in** (split at 120, 700 and 4000 Hz).
  Only the lift is added on top. With no lift, every sample passes through bit for bit.
- **Each range follows its own level and the level of everything, half and half.** Detail comes up
  under a loud bass, and the tone of the mix stays close to what it was. Quiet highs gain a little more.
- **The lift follows a held envelope, not the waveform**, so it adds no harmonics. It looks 8 ms
  ahead and is gone before a hit arrives.
- **A range under -60 dB is lifted less, under -76 dB not at all**, so hiss stays down.
- **Limit** is the one from The Make 'Er Louderer without the parts that shave or clip and without the
  late attack. It only turns the level down, 5 ms ahead, reading peaks between samples (8x). It
  never lets go further than the bass allows. Left and right are limited apart.

Latency is 640 samples at 48 kHz, reported to the host.

## Install
See `INSTALL-MAC.txt` and `INSTALL-WINDOWS.txt` (included in each download).

## Build
GitHub Actions (`.github/workflows/the-lowkey-louderer.yml`) builds every push that touches this
folder. Download "The-Lowkey-Louderer-Mac-..." or "The-Lowkey-Louderer-Windows" from the run's Artifacts section.

Locally (CMake 3.22+, JUCE is fetched automatically):

```
cmake -S the-lowkey-louderer -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Add `-DLOWKEY_TESTS=ON` and build `LowkeyLoudererTests` for the offline checks. Run it with a
folder name for pictures too, and `pictures` after it for pictures only.

Lettering is Montserrat (SIL Open Font License, `Resources/Montserrat-OFL.txt`). JUCE is used
under its AGPLv3 / JUCE licence terms; check the JUCE licence before selling the plug-in.
