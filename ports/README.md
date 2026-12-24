# Small ports from Modded Cycles (plan phase B5)

Implementation notes for three Modded Cycles features to bring to the native Model:Samples OS 1.13:
**tempo up to 546 BPM**, **easier trig removal** and **step record**. They come from Modded Cycles' notes and
generators at commit `259441967e39b283e458e5027eda27c86a663562` (MIT). All three are tested on a real Model:Cycles.

**Every address below is Model:Cycles OS 1.13.** The Samples OS shares the codebase, but its addresses are
different (example: the firmware write is `0x40092304` on the Cycles, `0x40091488` on the Samples, notes/41), so
each port starts by finding the same functions in the Samples image. That needs B2 (the stock
`model-samples_OS1.13.syx` on the dev machine, emulator set up). Nothing here can be built or tested before that.

Common method for each port, the one Modded Cycles uses:

1. **Locate.** For every Cycles address used, take the stock bytes around it from the Cycles image and search for the
   same pattern in the Samples image (relative branches and `pea (x,pc)` survive a shift; absolute `jsr` targets
   need masking). Record the Samples address next to the Cycles one in a table in the port's generator.
2. **Generate.** A `gen_<port>.py` that checks the stock bytes at every write before patching (refuse on mismatch),
   then emits the patch in the format the build uses (elekloader `.elemod` for publishing, see the plan).
3. **Prove in the emulator.** Port the Cycles test (`tools/emu/test_<port>.py`) and run it on stock and patched
   Samples images. Same pass criteria as on the Cycles (tables below).
4. **Check the knob map.** The claims are already in `knobmap/knob-map.toml` (`tempo-max`, `trig-hold`, `step-rec`);
   tag the hooks with `@knobmap` comments.
5. **Device test** (Callum flashes): the steps under each port.

Order: tempo-max (data only, smallest), then trig-hold (3 hooks), then step record (6 hooks, the biggest).

---

## 1. Tempo up to 546 BPM (`tempo-max`)

Sources: `notes/38-tempo-546-bpm.md`, `tools/gen_tempo_max.py`, `tweaks/model-cycles_OS1.13/42-tempo-max.json`,
`tools/emu/test_tempo_max.py`.

**Why 546.** The project stores tempo in 1/120 BPM in a **16-bit** field, so 65,535 / 120 = 546.1 is the ceiling
without changing the project format. The tweak uses 65,520 = 546.0 BPM (a whole wheel step). Going higher would
change how stock firmware and Transfer read projects, so no.

**What changes (Cycles addresses).** The 30–300 BPM limits are the constants 3,600 / 36,000 in six places:

| Address | Function | Role |
|---|---|---|
| `0x4000c86e` | `0x4000c846` | writing the tempo into the project (16 bits) |
| `0x400123cc` | `0x4001238e` | pattern tempo (32 bits) |
| `0x4003d4bc` | `0x4003d4b8` | Tempo menu wheel |
| `0x40058b94`, `0x40058b9c` | `0x40058b62` | engine: applied tempo |
| `0x40058bc6`, `0x40058bce` | `0x40058bb4` | engine: pending tempo (load, tap tempo) |
| `0x4008064c`, `0x40080654` | incoming MIDI clock | tempo from the last 24 clock intervals |

Plus two **load checks** that reset anything outside 30–300 to 120 BPM (`0x4005aac0`, `0x4005b3f6`): raise to
65,520 − 3,600 = 61,920.

**One real fix, not just limits: the LFO.** Above 351.6 BPM the LFO phase step can exceed one cycle and the
"subtract one cycle" wrap at `0x40091ba4` is no longer enough (LFOs go erratic). The tweak replaces 18 bytes at
`0x40091bd8` with a loop that subtracts (or adds) cycles until the phase is back in range:

```
move.l #1382400000,d1 ; tst.l d7 ; bge.s 1f ; neg.l d1
1: sub.l d1,d2 ; bra.s 0x40091ba4 ; nop
```

Below 351.6 BPM it runs once, so nothing changes in normal use.

**Checked safe up to 546 on the Cycles** (all readers of the tempo): sequencer musical time (32-bit, signed
comparisons), note-length progress (`muls.l`, safe to 703 BPM), synced delay (division), MIDI clock out
(218 pulses/s), display (`546.0` fits the 3-digit field). **Model:Samples extra to check:** drumkilla's stretch
BPM mode and anything else in the Samples' sample engine that multiplies by tempo (the Cycles has no sample
engine, so notes/38 did not cover it), and our ACID engine's slide timing.

**Size:** 12 writes, no free space needed.

**Pass criteria (emulator):** tempo functions accept 30–546.0; project, pattern and wheel clamp at 546.0; MIDI
clock in at 400 and 546 is followed; a project saved at 400 or 546 reloads at that tempo; all 6 LFOs wrap correctly
from 120 to 546 BPM.

**Device test:** set 546 BPM, play a pattern with a synced LFO, save, power-cycle, reload. A project saved at
400 BPM opens at 120 BPM on stock firmware (expected, documented).

---

## 2. Easier trig removal (`trig-hold`)

Sources: `notes/33-effacer-un-trig.md`, `tools/gen_trig_hold.py`, `tools/machines/trig_hold/trig_hold.S` (3.2 KB),
`tweaks/model-cycles_OS1.13/41-trig-hold.json`, `tools/emu/test_trig_hold.py`.

**The stock problem.** A step key held past **200 ms** (24 ticks of the 120 Hz key-hold clock, constant at
`0x40148cc8`) turns into "show this trig's settings / p-lock" and the trig is **kept** on release. With the
19 ms release debounce, a tap must be shorter than about 180 ms to remove a trig, which the soft Model keys make
hard. The same complaint exists for the Model:Samples.

**The fix.** Not the global constant (it times every key: pads, TRACK, FUNC). Three hooks in
`PatternGridView::consumeKeyEvent` (`0x40022382`), each replacing a 6-byte `jsr`:

| Address | Was | Hook | Does |
|---|---|---|---|
| `0x4002249c` | `jsr 0x40072490` (FUNC?) | `th_press` | stores the press time per step key (`code & 15`, 16 x 16-bit), same answer |
| `0x40022d44` | `jsr 0x40072460` (hold?) | `th_hold` | if the step has a pending action (remove, or note/lock swap), accept the hold only after **500 ms**; before that, swallow the event (hold events keep coming every 66.7 ms) |
| `0x40022da6` | `jsr 0x4006b736` (hold marked?) | `th_release` | also keep the trig if the press lasted over 500 ms (covers a second key stealing the hold events) |

Untouched: an empty step still places a trig at once and shows its settings at 200 ms; turning a knob while
holding still keeps the trig (p-lock); copy/paste/clear of locks unchanged. Press times use the event timestamp
(DMA timer 0, units of 0.485 ms in 16 bits, wraps at 31.8 s, harmless).

**Size:** 134 bytes of code + 32 bytes of times. On the Cycles they live in a freed sprite mask (`0x4015c044`,
`tools/sprites.py`). **Samples:** needs its own free space; use whatever free-space registry B2 sets up, and check
it against drumkilla's mods (they also use free space).

**Tunable:** `T_MS = 500` in the generator.

**Pass criteria (emulator, contact time → result):** 100–170 ms removed (both); 190–470 ms removed (stock: kept);
520 ms and up kept, settings shown at ~527 ms. Empty step, knob-while-held, overlapping presses, FUNC + trig as on
the Cycles.

**Device test:** normal tap on a trig removes it first time; holding shows settings after about half a second and
keeps it; hold + turn a knob keeps the trig with its lock; tap an empty step places a trig.

---

## 3. Step record (`step-rec`)

Sources: `notes/73-step-record.md`, `tools/gen_step_rec.py`, `tools/machines/step_rec/` (`step_rec.c` 10 KB,
`step_rec_hooks.S`, `step_rec.ld`), `tweaks/model-cycles_OS1.13/45-step-rec.json`, `tools/emu/test_step_rec.py`.

**Behaviour (as tested on the Cycles):**

- Sequencer stopped, **double-press REC** (no FUNC/TRACK held): step record on, popup `Step-rec: ON`, step 1 blinks.
  A single press of REC is still grid recording; REC + PLAY is still live recording.
- Notes from the **trig keys** (active track, keyboard) and the **pads** (their own track) go onto the current step.
  Notes held together land on the same step; the step advances on the last release.
- **PLAY** skips a step, **STOP** goes back one. REC again, or passing the last step, leaves.
- Knobs turned during step record become **p-locks** on the following notes of that track; on exit the track's
  sound goes back to how it was.
- Forced exits: sequencer started (e.g. MIDI start), grid recording turned on, pattern changed.

**How (Cycles).** Nothing new in the sequencer: notes are written exactly like the OS's live-record writer
(`0x40012158`: trig, note, velocity, micro 64), knobs exactly like its live-record p-lock (`0x4001646a`); the proof
compares project memory byte for byte with what live record produces. Six hooks:

| Address | Was | Hook | Role |
|---|---|---|---|
| `0x400243d6` | `moveq #10,d0 ; cmp.l d4,d0 ; beq.s` (TransportView) | `sr_key` | REC/PLAY/STOP handling |
| `0x4000721c` | `jsr 0x4006ba76` (live rec?) | `sr_on` | write the played note |
| `0x40007120` | `jsr 0x4006ba76` | `sr_off` | note release, advance |
| `0x4000bae0` | `movea.l d0,a0 ; move.w d4,20(a0,d2.l*2)` (sound word setter) | `sr_set` | remember the old value, record the lock |
| `0x40006a76` | `jsr 0x40076ca2` (LED frame) | `sr_leds` | blink the current step and page |
| `0x400081e4` | `jsr 0x40082464` (`rts`, 30 Hz UI tick) | `sr_tick` | blink timer, forced exits |

Key facts it relies on: key event flags (bit 0 press, bit 1 FUNC, **bit 2 double press** within 32 ticks /
267 ms); transport codes 9 = REC, 10 = PLAY, 11 = STOP; every played note posts a type-12 message to the UI
(`0x4008171e` note on, `0x4008145e` note off); sound words at sound + 20 + 2k.

**Size:** 24 writes: 9 code areas (in freed sprite masks on the Cycles), 9 sprite redirects, 6 hooks; 248 bytes of
variables in an unused RAM gap (`0x4233e800`). **Samples:** needs about 2.4 KB of free code space and 248 bytes of
RAM, both to be found and registered in B2. It is C (m68k-elf-gcc), so it needs the full toolchain from the dev
container.

**Model:Samples differences to design for:**

- The Samples' sound words differ from the Cycles' (sample start/length instead of machine parameters). Recording
  knob moves as locks should still go through the stock setter, so it should carry over; check drumkilla's
  attack (FUNC + DECAY) and modkit's per-step Strch/Duck locks are recorded too, or left out on purpose.
- Pads: on the Samples, pads trigger the track's sample. The Cycles proof started at `0x4008171e`, where pad and
  keyboard notes arrive; check the Samples' equivalent is the same path.
- Knob map: claims `key:REC(double)` (stopped), and refines TRIG / PAD / PLAY / STOP in the `step-rec` view only.
  No conflict with `trig-preview` (grid view) or `trig-hold` (grid view).

**Pass criteria (emulator):** as notes/73 section 5: single REC / PLAY / STOP unchanged; double REC while playing
or with FUNC does nothing; notes, chords, PLAY / STOP stepping, exit after the last step; project memory equals the
live-record result for the same notes and locks; outside step record, everything identical to stock.

**Device test:** the 7-step plan of notes/73 section 6 (double REC, trig keys, pads chord, PLAY/STOP stepping,
DECAY lock on two notes then sound restored, a 32/64-step pattern, with a MIDI keyboard).
