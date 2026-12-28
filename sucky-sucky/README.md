# Sucky Sucky

Over the top upward compressor by All My Wavs, for the effects rack. AU + VST3 for Mac, VST3 for
Windows. Works in Logic Pro and Ableton Live.

One dial, **Suck**. At 0% the tone and level are untouched. The further it goes, the more the quiet parts are pulled up,
and the harder that pull ducks out of the way of every hit and rushes back in. The middle of the logo is pulled in with it.
Put the mouse on the small i for what it does. Double-click the dial to go back to 0. Drag the bottom-right corner to resize the window.

## How it sounds the way it does
It starts from what makes OTT sound like OTT, without the half that turns loud parts down.

- **Three ranges, split where OTT splits them** (88.3 Hz and 2.5 kHz, 24 dB per octave).
- **OTT's ratio, 1:4.17**, at 100%. Everything under about -12 dB (highs: -15) is pulled up, by at most 32 dB.
  Hits above that stay where they are. The dial scales the pull in dB.
- **Highs count as loud at almost the same level as mids**, which gives the sheen.
- **Lows get about a third of the pull** (at most 12 dB), and bass that leaks into the mids is kept out of what the mids add.
- **The suck:** the pull is gone by the time a hit lands (it looks 3 ms ahead). Then it rushes back at a steady
  number of dB per second, quicker in the highs. A quiet pad is back up about 0.3 seconds after a hit.
- **Highs don't turn harsh** (`Source/dsp/Ease.h`). Nine narrow ranges from 3 to 12 kHz are compared with the ones
  around them. One that sticks out is pulled up less. Highs that end up well over the mids, as in an S, are
  pulled up a little less altogether. Only the pull is eased, so the highs of the track itself are never turned down.
- **Silence stays silent.** The pull fades out between -66 and -90 dB.
- Left and right move together.

- **Half of the added loudness is taken back** (`Source/dsp/Half.h`): what would be 10 dB louder comes out about 5 dB louder.
  It measures the sound before and after the pull and turns the output down slowly, so the suck itself doesn't change.
- **GM (Gain Match)** takes back all of it, so the volume stays the same as the dial goes up. It starts off.

Without GM it still makes things somewhat louder. It has no limiter, so peaks can come out higher than they went in. Latency is 144 samples at 48 kHz, reported to the host.

## Install
See `INSTALL-MAC.txt` and `INSTALL-WINDOWS.txt` (included in each download).

## Build
GitHub Actions (`.github/workflows/sucky-sucky.yml`) builds every push that touches this folder.
Download "Sucky-Sucky-Mac-..." or "Sucky-Sucky-Windows" from the run's Artifacts section.

Locally (CMake 3.22+, JUCE is fetched automatically):

```
cmake -S sucky-sucky -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Add `-DSUCKY_TESTS=ON` and build `SuckySuckyTests` for the offline checks. Run it with a folder name for pictures too,
and `pictures` after it for pictures only. `tools/logo.py` draws the logo.

Lettering is Montserrat (SIL Open Font License, `Resources/Montserrat-OFL.txt`). JUCE is used
under its AGPLv3 / JUCE licence terms; check the JUCE licence before selling the plug-in.
