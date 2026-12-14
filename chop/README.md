# Chop and Live Chop (plan step B6)

Break chopping for drum and bass on the Model:Samples, as two features that share one
slice table and one set of moves:

- **Chop** is set per track and saved with the pattern. The pattern is chopped the same
  way every time it plays. **Commit** writes the chop into the pattern as normal slice steps.
- **Live Chop** works only while you hold a key combination. Nothing is saved, and when you
  let go the pattern is exactly where it would have been.

This folder holds the engine (portable C for the device's ColdFire CPU) and a PC harness
that chops breaks at 170 to 175 BPM, writes WAV files and checks them for clicks and
dropouts. Nothing here touches a device or any Elektron firmware.

## Listen on a PC

```sh
cd chop
make check      # builds, renders every scenario, runs the checks (needs cc, make, python3)
```

The WAV files land in `chop/build/renders/`. Each one comes from a scenario in
[`scenarios/`](scenarios), a short text file (break, tempo, Chop settings, Live Chop presses).
The breaks in [`breaks/`](breaks) are from the project's own CC0 test pack.

| Render | What you hear |
| --- | --- |
| 01-straight-amen-174 | Chop off. Plays the loop bit for bit (the checker proves it) |
| 02-jungle-amen-174 | Jungle style, amount 60, snare-roll fill on bar 4 |
| 03-roller-172 | Roller style, amount 40: swaps and stutters, keeps the groove |
| 04-halftime-think-170 | Half-time phrases on the think-style break |
| 05-glitch-dusty-174 | 4-bar dusty loop in 32 slices (8th notes), glitch style |
| 06-amen174-at-170 | A 174 break in a 170 project, no time-stretch |
| 07-amen170-at-175 | A 170 break in a 175 project |
| 08-plocks-174 | Amount and style p-locked per step: calm, then bar 4 goes wild |
| 09-live-all-moves-174 | All eight Live Chop moves held in turn, plus triplet and 1/64 rolls |
| 10-live-over-straight-172 | Live Chop over the plain loop: beat repeats, triplet rolls, a fill |
| 11-equal16-jungle-174 | Equal slicing, 16 slices |
| control-hardcuts | Same as 02 with the crossfades switched off. It clicks on purpose |

## What the checks prove

`tools/check_chop.py` runs on every render (standard library only):

| Check | How |
| --- | --- |
| No clicks | At every hit start and every gate end, the render's sharpest edge (second difference) must not exceed the source audio's own edges at the same read positions, plus what a 1 ms gain ramp can add. `control-hardcuts` must fail this check, so we know it can see clicks |
| No dropouts | An ideal hard-cut render is rebuilt from the hit log. Wherever a hit is meant to sound, the real render may not be more than 12 dB quieter (5 ms blocks) |
| Chop off is transparent | Amount 0 at the loop's tempo equals the loop, bit for bit |
| Same chop every pass | The pattern's second pass equals its first |
| Commit | The committed steps, played with Chop off, give identical audio |
| Live Chop saves nothing | Outside the held regions, the render equals a render with no presses, bit for bit. Inside, every move must change the sound |
| Integer only | `make m68k` builds the engine for a 68k CPU with no FPU and fails if any floating-point helper is pulled in |

"Gaps" in the report are places where nothing is meant to sound, such as the space after a
gated hit in a half-time phrase. They aren't errors.

## How it works

### Slice table (`engine/chop_slice.c`)

Built once when the sample is assigned, stored with the sound (about 170 bytes).

- **Slices**: 8, 16 or 32. With a 2-bar break, 32 slices are 16th notes.
- **Detection**: *equal* (grid) or *transients*. Transient mode keeps the count fixed and
  snaps each grid point to the strongest attack within a quarter step, so slice n still
  belongs to step n and an unchopped pattern replays the loop. The attack finder uses the
  energy of the sample-to-sample difference per 1.3 ms hop against a slowly falling held
  peak, so a kick's body or the room tail doesn't hide the next hit.
- **Start points** sit 1 to 2 ms before the attack, on the quietest nearby sample.
- **Roles**: kick, snare, hat or other, from the low, mid and high energy a slice *adds*
  (16 ms after its start minus 16 ms before). Swaps only trade a kick for a kick and a
  snare for a snare, so the groove stays readable. It is a heuristic: on the test breaks it
  gets the main kicks and snares right and sometimes calls a ghost note or open hat a kick.

### Chop (`engine/chop_moves.c`)

Track Setup > Chop: Slices, Detection, **Amount** (0 to 100), **Style**, **Seed**, **Fill**
(off, every 4 or 8 bars). Amount and Style can be p-locked per step.

Every trig gets a move with probability Amount. Each decision is a hash of the seed and
the step, so there is no running state: the chop is the same on every pass, a p-lock on
one step never changes another step, and Commit just evaluates each step once.

| Move | What it does |
| --- | --- |
| Swap | another slice with the same role |
| Shuffle | any slice |
| Reverse | the slice backwards, swelling into its attack |
| Stutter | repeat the previous slice |
| Ratchet | 2, 3 or 4 hits in the step, on the last beat of a bar |
| Half-time | a whole beat at half speed: every other slice, each played twice as long |
| Fill | last bar of the phrase, second half: snare roll with ratchets rising 2, 3, 4 |

| Style | Leans on |
| --- | --- |
| Roller | swaps and stutters, few reverses |
| Jungle | everything, classic amen chops |
| Half-time | half-time beats |
| Glitch | stutters, and ratchets anywhere in the bar |
| Random | shuffles |

**Commit** returns ordinary steps: trig, slice, reverse flag, ratchet count.

### Live Chop

Proposed keys from the plan: hold RETRIG and press a trig key. Keys 1 to 8 pick the move,
keys 9 to 16 the rate (1 bar, 1/2, 1/4, 1/8, 1/8T, 1/16, 1/32, 1/64). The final keys are
settled when the knob map is written.

| Key | Move |
| --- | --- |
| 1 | Roll: retrigger the playing slice at the rate |
| 2 | Stutter: beat repeat, loops the audio from the press point |
| 3 | Reverse every slice |
| 4 | Half-time from the press point |
| 5 | Shuffle: a random slice every rate |
| 6 | Swap every trig within its role |
| 7 | Fill: snare roll that doubles its speed every beat |
| 8 | Scatter: the Chop moves at full amount, new seed each press |

A press starts on the next step. The pattern keeps running underneath on its own voice
path, and Live Chop plays on a second one. A 1 ms crossfade switches between them on
press and release, which is why letting go lands exactly in place.

### Playback (`engine/chop_play.c`)

On the device a Chop step will most likely drive SMPL START and length on the stock
sample voice. This voice is the PC reference for what that playback has to do:

- each hit fades in over 1 ms, and the hit it replaces fades out over the same 1 ms;
- a slice stops (1 ms fade) where the next slice in the loop starts, so a moved slice never
  drags in the attack of the hit that followed it;
- when the next trig is just the next slice at the loop's own tempo, the voice plays
  straight through with no retrigger, so unchopped stretches keep the break's own timing.

### Device constraints

- C99, integer and fixed-point only, no `malloc`, no globals; all state lives in structs.
- No division per sample. The audio loop is a few adds and one multiply per voice
  (6 voices max, usually 1 or 2, 2 paths only while Live Chop is held).
- Chop's per-step work is a handful of hash and table lookups once per 1/16 step (more on a
  very sparse pattern, where it looks ahead up to 64 steps for the next trig).
- `make m68k` compiles the engine for a 68020 with soft-float (LLVM has no ColdFire model)
  and fails if any floating-point helper is linked. ColdFire has hardware integer divide.

## Known limits and open questions

- **Tempo**: slices follow the project tempo by retriggering on the grid (06 and 07), with
  no time-stretch. Far from the loop's tempo, a slower project leaves gaps after each slice.
  Time-stretch (plan step B4) covers that.
- **Half-time** gates each slice, so it leaves space after each hit (04). A "let ring"
  option is easy to add if that sounds too choppy.
- **Early hits**: a hit the drummer played ahead of the grid is pulled onto the step when it
  is moved somewhere else. Played in order, it keeps its own timing.
- **Device**: whether the stock voice can be driven per step like this, and whether it
  needs this crossfade, is the device-side work in B6. Reverse and ratchet in committed
  steps need the Slice mode extension. The stock RETRIG may cover ratchets.
- **Roles** are a heuristic tuned on synthesized breaks. Real recorded breaks may need
  the thresholds adjusted.
