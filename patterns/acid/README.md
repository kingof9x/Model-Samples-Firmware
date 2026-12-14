# ACID test patterns

Each `.txt` file is one pattern for `tools/acid-render`. Lines starting with `#` are comments (a `#` inside a note, as in `D#2`, is a sharp).

Settings (all 0 to 127, like the device's knobs, unless noted):

| Setting | Meaning | Default |
| --- | --- | --- |
| `bpm` | tempo | 130 |
| `cut` | cutoff | 40 |
| `res` | resonance | 90 |
| `env` | env mod | 80 |
| `decay` | filter and amp decay | 50 |
| `drive` | saturation | 0 |
| `wave` | `saw` or `square` | saw |
| `gate` | 1: notes hold for their length, then decay; 0: decay at once | 1 |
| `loops` | how many times the pattern plays | 2 |

After the word `steps`, one line per sixteenth:

- `.` is a rest.
- `C2`, `D#2`, `Bb1` is a note (C4 = MIDI 60).
- A number after the note is its length in steps: `C2 2`.
- `S` slides into this note from the previous one, if that note is still held: `G2 S` or `G2 2 S`.
