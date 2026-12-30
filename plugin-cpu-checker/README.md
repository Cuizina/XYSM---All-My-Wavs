# Plugin CPU Checker

A Mac app that measures how much CPU installed Audio Unit and VST3 effects use, side by side.

- Each plug-in is loaded in a second copy of the app (`--measure`), so a crash stays there and no other plug-in's work is counted.
- The same music-like sound is made before the clock starts. Only the plug-in's `processBlock` is timed, with the thread's own CPU clock.
- **CPU** is the middle of five passes over ten seconds, plus any helper threads. **Worst spike** is the busiest buffer that comes back in every pass.
- **Window open** is what the rest of the process uses with the editor showing, less what it uses without it. Drawing that macOS itself does isn't included.
- **No sound** is measured after 15 seconds of silence. **Would fit** is 80% of all cores divided by CPU, or by the CPU at playing speed if that's higher.
- The percentages aren't meant to match a DAW's meter. The order, and how many times heavier one is, should carry over.

Checks: `--list`, `--try <part of a name> [buffer size]`, `--picture <file> [empty]`.
