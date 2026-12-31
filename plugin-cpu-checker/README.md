# Plugin CPU Checker

A Mac app that measures how much CPU installed Audio Unit and VST3 effects use, side by side.

- Each plug-in is loaded in a second copy of the app (`--measure`), so a crash stays there and no other plug-in's work is counted.
- The same music-like sound is made before the clock starts. Only the plug-in's `processBlock` is timed, with the thread's own CPU clock.
- **CPU** is the middle of five passes over ten seconds, plus any helper threads. **Worst spike** is the busiest buffer that comes back in every pass.
- **Rating** is CPU in ten fixed steps: under 0.5, 1, 2 (light), 3.5, 5, 8 (medium), 11, 15 (heavy), 25 and over (very heavy).
- **Window open** is what the rest of the process uses with the editor showing, less what it uses without it. Drawing that macOS itself does isn't included.
- **No sound** is measured after 15 seconds of silence. **Would fit** is 80% of all cores divided by CPU, or by the CPU at playing speed if that's higher.
- **Find the max** turns the knobs by itself: presets, everything up, random mixes, then one knob at a time from the heaviest of those, for up to a minute. A try is cut short as soon as it is clearly lighter than what it has to beat, and a later search of the same version starts from what the last one found. The heaviest settings then get the same test. It can miss the very worst mix. Which settings they were is in the line at the bottom and in Copy results.
- The percentages aren't meant to match a DAW's meter. The order, and how many times heavier one is, should carry over.

A VST3 file that holds several plug-ins is measured through just one of them; the Audio Units of the same maker are listed one by one.

Checks: `--list`, `--try <part of a name> [buffer size] [max]`, `--picture <file> [empty]`.
