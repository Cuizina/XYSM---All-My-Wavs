# Reliant Meter

Loudness meter, stereo image and visuals for the record label Reliant, by All My Wavs. AU + VST3 for Mac,
VST3 for Windows. Works in Logic Pro and Ableton Live. It never changes the sound and adds no delay.

## Three views
- **Spectrum:** 64 bars from 32 Hz to 17 kHz, tilted by 3.6 dB per octave so a finished song looks about even.
- **Cloud:** the stereo image as dust. What both sides share goes up and down, what they don't goes left and right.
  Lows are deep teal, mids bright teal, highs nearly white.
- **Wave:** 50 ms of the sound, held still by starting it where the lows cross zero.

The logo flashes when the lows jump, so on the kick. The button at the top right opens full screen: only the logo and the
view. Move the mouse for the buttons, press 1, 2, 3 or the arrows to switch, Esc or a double-click to leave.

## The numbers
- **LUFS** (ITU-R BS.1770 / EBU R128): the whole song (gated), the last 3 seconds, and right now (400 ms).
  The round arrow starts the whole song and the true peak over.
- **True Peak:** the highest peak since then at four times the rate. Red over 0 dB.
- **Punch:** the highest true peak of the last 3 seconds minus their loudness.
- **Mono Check:** how alike left and right are, from -1 to 1. "Careful" under 0.35, red under 0.
- **Width:** how much of the lows (under 150 Hz), mids and highs (over 2.5 kHz) differs between the sides. Lows turn red over 30%.

Measuring goes on while the window is closed (`Source/dsp/Meter.h`). The pictures are worked out in `Source/Scene.h`
and drawn in `Source/Stage.cpp`.

## Install
See `INSTALL-MAC.txt` and `INSTALL-WINDOWS.txt` (included in each download).

## Build
GitHub Actions (`.github/workflows/reliant-meter.yml`) builds every push that touches this folder.
Download "Reliant-Meter-Mac-..." or "Reliant-Meter-Windows" from the run's Artifacts section.

Locally (CMake 3.22+, JUCE is fetched automatically):

```
cmake -S reliant-meter -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Add `-DRELIANT_TESTS=ON` and build `ReliantMeterTests` for the offline checks. Run it with a folder name for pictures too.

Lettering is Inter Display (SIL Open Font License, `Resources/Inter-OFL.txt`). JUCE is used
under its AGPLv3 / JUCE licence terms; check the JUCE licence before selling the plug-in.
