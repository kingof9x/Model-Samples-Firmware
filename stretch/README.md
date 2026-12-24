# stretch: AUTO tempo-locked time-stretch (B4, PC side)

PC-side work for the modded-samples **AUTO stretch** (plan item B4): a loop
dropped on a track plays in time at the project tempo, with its tempo and
length read from the file name, using one of two algorithms:

- **AKAI**: cycle-repeat stretch, grainy at big ratios (jungle/DnB character).
- **CLEAN** (new): WSOLA, which picks each splice point where the waveform
  matches, then crossfades.

Nothing here touches the device or the stock OS. The engine is integer-only C
that builds for the Model:Samples CPU (ColdFire MCF54415, no FPU, no DSP), and
its cost is measured by counting every ColdFire instruction in an emulator.

## Files

| Path | What it is |
|---|---|
| `src/fname_tempo.c/.h` | Reads BPM and bars from a file name, with fallbacks. No libc, no floats. |
| `src/stretch.c/.h` | The stretch voice: STD / AKAI / CLEAN, tempo-locked to the sequencer. |
| `tests/test_fname.c` | 25 parser cases (`make test`). |
| `tests/fuzz_stretch.c` | 500 random voices (short samples, wide searches, low pitch) under AddressSanitizer and UBSan (`make fuzz`). |
| `tools/stretch_render.c` | Harness: plays a loop like the M:S would (a trig every Len, 32-frame blocks, optional tempo ramp) and writes a WAV plus a JSON line. |
| `tools/analyze.py` | Measures lock, seam, onsets, colour and chord artifacts; writes `results/report.md`. numpy only. |
| `tools/cf_bench.c`, `tools/cf_count.py` | ColdFire build of the engine and an instruction counter running under `qemu-m68k -cpu cfv4e`. |
| `tools/make_test_loops.py` | Makes the two synthetic test loops (a sustained chord, 16th-note clicks). |
| `run_all.sh` | Builds, tests, renders the tempo matrix, counts instructions, writes the report. |
| `results/report.md` | The latest report (also as `report.json`). |

## Run it

On Linux or WSL2 Ubuntu:

```bash
sudo apt install build-essential python3-numpy gcc-m68k-linux-gnu qemu-user
cd stretch
./run_all.sh                       # synthetic loops only
./run_all.sh path/to/pack-loops    # also the three test-pack loops
```

Renders go to `stretch/out/renders/`. One render by hand:

```bash
make
./build/stretch_render brk01-amenish_165bpm_4bar.wav out.wav --algo clean --tempo 140
```

Options: `--algo std|akai|clean`, `--tempo BPM`, `--tempo-end BPM` (ramp),
`--loops N`, `--cyc N` (AKAI cycle / CLEAN hop in frames), `--search N`,
`--decim N`, `--match N`, `--xfade N` (AKAI declick), `--pitch SEMITONES`,
`--free` (one trig with LOOP instead of a trig every Len), `--name NAME`
(parse this name instead of the file's).

## How AUTO reads the file name

`ft_from_name()` finds, case-insensitively and anywhere in the name:

| Tag | Examples | Meaning |
|---|---|---|
| tempo | `174bpm`, `174 BPM`, `174_bpm`, `92.5bpm`, `bpm174`, `bpm_174` | source tempo |
| length | `4bar`, `4bars`, `4 Bars`, `0.5bar`, `4br`, `6beats` | length in bars (beats) |
| bare number | `amen-174.wav` | tempo, **only** if it makes the file a clean ½/1/2/4/8/16 bars (±2%) or matches a bar tag |

Then, with the file length in frames:

1. tempo **and** bars: both are used; a length mismatch is reported (`err_pm`) for trimmed or mislabelled files.
2. tempo only: Len = frames ÷ 48000 × BPM ÷ 60 × 4, to the nearest sixteenth.
3. bars only: the tempo follows from the length.
4. nothing: try 1, 2, 4, 8 and 16 bars and pick the one whose tempo is nearest the project tempo. Half/double time is ambiguous here (2 bars at 87 vs 4 bars at 174), which is why a tag always wins.

Numbers inside words are ignored (`brk01`, `909kick`), and so are values outside 20–999 BPM.
Whatever AUTO sets stays editable in the menu afterwards (plan decision).

## How the stretch works

The voice never measures elapsed time. The caller advances a sequencer
position in sixteenths, and the voice maps it to a source frame
(`frames per sixteenth = file length ÷ Len`). A tempo change only changes how
fast that position moves, so a loop cannot drift from the pattern, including
during tempo ramps.

- **AKAI**: every `cyc` frames (default 1200, 25 ms) the read head jumps to
  where the loop should be, then plays on at its own pitch. Optional `xfade`
  declick. This is a clean-room version built from drumkilla's description in
  [`docs/mods/stretch.md`](https://github.com/drumkilla/elektron-model-tweaks/blob/main/docs/mods/stretch.md):
  their stretch mod ships only as a compiled `.elemod`, so no code was copied
  (it is MIT, so porting it would also have been fine). It is the reference
  for comparison, not a replacement for theirs.
- **CLEAN**: every hop (default 512 frames, 10.7 ms) a new segment starts near
  where the loop should be, at the offset within ±256 frames whose waveform best
  matches what is playing now (sum of absolute differences on every 8th frame,
  so no multiplies), and is crossfaded in over the hop. The search for the next
  hop runs a few candidates per block while the current one plays, so the CPU
  load stays flat: no block carries a whole search.
- **End alignment (both)**: when the end of Len is near, the last segment is
  sized and placed so the read head reaches the file's last frame exactly when
  the sequencer reaches the end. The re-trig then continues from frame 0 with no
  step, so the seam is as clean as the file's own loop point.
- At the loop's own tempo both are bit-exact with the source (checked).
- Both take a pitch rate, so a transposed loop keeps its length (wiring that to the PITCH knob is part of the firmware step).

## Results (from `results/report.md`)

Renders: 5 loops (3 from the test pack, 2 synthetic) at 4–5 tempos each, plus
tempo ramps, pitch and setting variants: 63 renders.

| | AKAI (cyc 1200) | CLEAN (hop 512) |
|---|---|---|
| Lock to the sequencer | within 2 frames per 2 loops at fixed tempo; within 14 frames (0.3 ms) over an 8-bar 90→150 ramp, which is the harness's 32-frame tempo steps | same |
| Seam at re-trig | no bigger than the file's own loop point, every render | same |
| Extra (doubled) transients per 4-bar break | 24–52 | 7–13 |
| Extra transients, acid line | 53 | 7 |
| Onset timing error on breaks | 2–4 ms | about 4 ms (it may shift up to ±5 ms to find a match) |
| Colour (spectrum change), acid line | 3.2 dB | 1.1 dB |
| Sustained chord | 9.5 dB | 7.5 dB; **1.0 dB with hop 2048** |

So CLEAN is clearly cleaner on beats and basslines. On sustained chords both
short settings are rough; CLEAN with a long hop (`Cyc` 2048, search 900) fixes
that, but smears beats. That makes Cyc a per-track choice, short for beats and
long for pads, which matches how drumkilla's Cyc already works.

### CPU (ColdFire instruction counts, engine only)

| Setting | Instructions / frame | Most in one 32-frame block | ≈ CPU per track* |
|---|---|---|---|
| AKAI c1200 | 9 | 607 | 0.25 % |
| CLEAN hop 512 | 51–72 | ~3,250 | 1.5–2.1 % |
| CLEAN hop 2048 (pads) | 40–58 | ~2,850 | 1.2–1.7 % |
| CLEAN, pitch −5 st | 114 | 4,556 | 3.3 % |
| AKAI, pitch −5 st | 30 | 1,361 | 0.9 % |

\* At 250 MHz and 48 kHz there are 5,208 cycles per frame for the whole device.
The % assumes 1.5 cycles per instruction, a guess. Real cost needs measuring on
the unit (cache misses on sample RAM are the unknown). Six CLEAN tracks would
be about 9–13 % by this estimate, on top of the stock voice.

## Not done yet (needs the Windows workstation or the device)

- Hooking the engine into the firmware: drumkilla's stretch contributes a
  `mk_voice_fetch` hook through the modkit, which is the likely place; that
  needs the elekloader toolchain and the stock OS file.
- The menu: an `Algo` item (AKAI / CLEAN), AUTO reading the tag when a sample
  is assigned, BPM and Bars editable.
- Measuring real cycles on the unit, and deciding whether CLEAN needs a
  track limit.
- Listening on the device next to drumkilla's own AKAI-style stretch.
- Possible upgrades: transient-aware CLEAN (don't repeat a drum hit when
  slowing down), and stereo samples (the engine is mono).

## Licence

MIT (`LICENSE`). Test-pack loops are CC0 and self-synthesized; the two
synthetic loops are made by `tools/make_test_loops.py`.
