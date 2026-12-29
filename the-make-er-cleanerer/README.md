# The Make 'Er Cleanerer

A dynamic and spectral EQ by All My Wavs. It cleans a mix up before The Make 'Er Louderer or The Lowkey
Louderer make it loud. AU + VST3 for Mac, VST3 for Windows. Works in Logic Pro and Ableton Live.

It opens with four bands that are already working: flat until the sound gets loud in a band, then that band
dips, by 4 dB at most.

| Control | What it does |
| --- | --- |
| Dots on the graph | Left and right is the frequency, up and down is how far the band can go. The mouse wheel sets the width. |
| Drag a box | Selects several bands. Drag one of them up or down and they all move by the same amount. |
| Double-click the line | Adds a band, six at most. |
| Right-click a dot | Dynamic or Spectral, Stereo, Mid or Side, the shape, this track or the sidechain, solo, on or off, remove. |
| Click a dot | Opens the panel with everything else. |
| Dynamic, Spectral | Dynamic turns the whole band down while it is loud. Spectral only turns down what sticks out in it. |
| S (solo) | Plays only the range this band works on. It goes along to the next band you click, and never ends up in a bounce. |
| This track, Sidechain | What makes the band move: how loud this track gets, or another track picked in the host's side chain menu. |
| Gain | Turns that part up or down, all the time. The dip starts from there. Up to 16 dB up or 20 down. |
| Range | How far the band goes when it is loud: down to dip, up to lift. The same limits. |
| Threshold | Where it starts, next to the band's own level. |
| Sharpness | How narrow the cuts of a Spectral band are. |
| Attack, Release | How quickly it goes down and comes back. |
| AUTO | Picks the threshold (from what it heard, with listening on), and attack and release from where the band sits. |
| Zoom (top right on the graph) | Shows +16 to -20 dB, or closer: +8 to -12. It zooms out by itself when a band needs more room. |
| Listening on/off, Listen again | Off, AUTO thresholds start from what suits most mixes. On, it listens to 6 seconds of sound, fits them to it and holds them. |
| Hear what it takes out | Plays only what is being cleaned away. |
| Input, Mix, Output | Level into the bands, how much of the cleaned sound you hear, level out. |

The white line is what it is doing right now. The colored areas are how far each band can go.

## How it sounds the way it does
- **Nothing happens without a reason.** Below the thresholds, and with Gain at 0, every sample passes through bit for bit.
- **It listens, then holds.** With listening on, it takes in 6 seconds of sound (silence doesn't count) and sets each threshold from
  the loud moments there. A range that sticks out of a balanced mix gets a lower one. After that they stay, so the sound is
  the same every time you play it. Only a part that is much louder than what it heard makes it listen again.
- **Lows are treated differently from highs.** Automatic attack goes from about 45 ms at 30 Hz to 2 ms at 10 kHz, release
  from 320 to 55. Sudden low hits get extra time to come through. A band that has been down for long comes back more slowly.
- **Each band's level is read with steep sides and held for half a wave**, so bass doesn't set off the mids and held
  notes don't distort.
- **Spectral listens with an FFT but cuts with a minimum-phase filter**, so nothing is heard before a hit. It compares
  every frequency with an octave and a half around it. The lows get a picture eight times
  as long and their own row of narrow bells, so single bass notes can be told apart and turned down.
- **A band on the sidechain** takes its level, its threshold and what sticks out from the other track. It moves about five
  times as quickly, so it is out of the way when the hit comes.
- **The top end is what you see.** Textbook digital EQ bands squeeze together near 20 kHz. These are fitted to the drawn
  curve instead, within 0.3 dB up to 20 kHz (a 9 kHz band at -12 dB was up to 4 dB off before), with no extra delay.
- **Left and right always move together.**

The delay is half an FFT: 512 samples at 48 kHz (11 ms), reported to the host.

## Install
See `INSTALL-MAC.txt` and `INSTALL-WINDOWS.txt` (included in each download).

## Build
GitHub Actions (`.github/workflows/the-make-er-cleanerer.yml`) builds every push that touches this folder. Download
"The-Make-Er-Cleanerer-Mac-..." or "The-Make-Er-Cleanerer-Windows" from the run's Artifacts section.

Locally (CMake 3.22+, JUCE is fetched automatically):

```
cmake -S the-make-er-cleanerer -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Add `-DCLEANERER_TESTS=ON` and build `MakeErCleanererTests` for the offline checks. Run it alone for all checks, with
`sound`, `listening`, `hosts` or `hands` for some of them, or with any other name to put pictures in that folder.

Lettering is Montserrat (SIL Open Font License, `Resources/Montserrat-OFL.txt`). JUCE is used
under its AGPLv3 / JUCE licence terms; check the JUCE licence before selling the plug-in.
