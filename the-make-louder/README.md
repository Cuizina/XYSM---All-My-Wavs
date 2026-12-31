# The Make 'Er Louderer

Inflator, clipper and limiter in one plug-in, by All My Wavs. AU + VST3 for Mac, VST3 for
Windows. Works in Logic Pro and Ableton Live.

| Control | What it does |
| --- | --- |
| Input | Level into the first panel, up or down 18 dB. |
| Inflate, Amount | Lifts the quiet and middle levels and leaves full-scale peaks where they are. Clean follows the level and adds next to no harmonics; Thick follows the waveform, which adds harmonics and density. |
| Clip, Gain and ceiling | Pushes into the ceiling and shaves what is over it. Soft starts bending well below the ceiling, Hard cuts flat at it. |
| Protect 808 | Off: Clip only shapes the wave. On: bass that is well over the line turns everything down a little first, so it stays clean. |
| Limit, Gain and ceiling | Pushes into a true-peak ceiling. Smooth to Punchy sets how fast it lets go (about 60 to 4 ms, and never further than the bass allows) and how much it clips: nothing at Smooth, most at Punchy. |
| Output | Level after Limit, down only (to -18 dB), so it can't push peaks back over the ceiling. The LUFS meter reads after it. |
| Power buttons | Take one panel out. |
| Drag Inflate or Clip by the name | Changes which comes first. Limit is always last. |
| Click a name | Slides that graph and its slider up and out of sight, or brings them back. The panel keeps working, and its power button stays. Its space stays free until another graph takes it. |
| Click the edge of a graph | Takes the space of graphs that are put away, and goes under their names. |
| Drag the edge of a graph | Widens that panel and narrows the others. Double-click an edge for equal widths. |
| Drag the scale on the left of a graph up or down | Makes the wave longer, up to 4x: from about 7 seconds across the graph to less than 2. The levels stay where they are. Double-click for normal length. |
| Preset box | A click opens the ten presets, the arrows step through them. A preset picks the panels, their character and Protect 808, and sets Inflate's amount and both gains to zero. Everything else stays. A star means something it set was moved. They are listed in `Source/Presets.h`. |
| Headphones | Hear the difference: plays only what the plug-in changes, with the loudness difference taken out. Rest the mouse on it for an explanation. |
| Oversampling | Off, 4x, 8x or 16x for Inflate, Clip and Limit, centered at the bottom. New ones start at Off, which uses the least CPU. Songs saved before 1.4.0 open at 8x, which is what they were made with. The figures are for 44.1 and 48 kHz: at 88.2 and 96 kHz the same choice runs half as high, above that a quarter. |
| dB added | The mint box: the gain dialled in, which is Inflate's "Added" reading plus Clip's and Limit's gain. A panel that is off counts 0. Ceilings and the output don't count. |
| LUFS | Bar: 400 ms. Big number: 3 s. White line and "Song": since playback started. Click to start over. |

The graphs show the louder of left and right, and of the wave's upward and downward swings.
Mint is what a panel is doing: the lift in Inflate, what is over the line in Clip, and
how far the level is held back, from the top, in Limit.

Rest the mouse on the small "i" by a character slider for what both ends do.

## How it sounds the way it does
- **Bass is read apart, but never turned down apart.** Its level is taken as a smooth envelope,
  so an 808 doesn't wobble the vocals and hats, and Limit holds one steady gain under a held
  note. Whatever is turned down is turned down as a whole, so the lows keep their place in the mix.
  With Protect 808 on, Clip eases the whole sound down when the bass alone is well over the line,
  then clips the rest.
- **With oversampling at 8x, Inflate and Clip run at about 384 kHz**, and only the change they make is brought back
  down. What they don't touch passes through bit for bit.
- **Limit** is three steps. It rides the gain, looking 3 ms ahead, reading peaks between samples
  (8x) and letting go quickly. It leaves part of each peak to be shaved off (oversampled too), a
  small part at first and more the harder it is pushed, so the body keeps rising. A last guard
  catches the little that grows back, so the true-peak ceiling holds. Bass is shaved less.
  Smooth shaves nothing. Punchy comes down up to 6 ms later, so the attack gets through. The
  shave has a rounded edge. Left and right are limited apart.
- With Limit off, its guard still trims the little that clipped peaks grow back when the
  ultrasonics are filtered out, so Clip's ceiling holds.

With oversampling on, it rests by itself while there is nothing for it to do, and the sound comes out the same.

Latency at 48 kHz is 238 samples at Off, 346 at 4x, 354 at 8x and 358 at 16x, reported to the host.

## Install
The first versions were called The Make Louder. The installer removes those. Songs that used them open with this one.

See `INSTALL-MAC.txt` and `INSTALL-WINDOWS.txt` (included in each download).

## Build
GitHub Actions (`.github/workflows/the-make-louder.yml`) builds every push that touches this
folder. Download "The-Make-Er-Louderer-Mac-..." (any of them) or "The-Make-Er-Louderer-Windows" from the
run's Artifacts section.

Locally (CMake 3.22+, JUCE is fetched automatically):

```
cmake -S the-make-louder -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Add `-DMAKE_LOUDER_TESTS=ON` and build `MakeLouderTests` for the offline checks. Run it with a
folder name for pictures too, and `pictures` after it for pictures only.

Lettering is Montserrat (SIL Open Font License, `Resources/Montserrat-OFL.txt`). JUCE is used
under its AGPLv3 / JUCE licence terms; check the JUCE licence before selling the plug-in.
