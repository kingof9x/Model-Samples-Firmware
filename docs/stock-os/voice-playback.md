# How stock Model:Samples OS 1.13 plays a voice (B2)

Map of the stock voice path, from a trig to the samples reaching the output, for
porting ACID (B1), stretch (B4), chop (B6) and arp (B7) onto the native OS.

**Source.** Elektron's `model-samples_OS1.13.syx` (sha256 `e11859b6…2e8`), unpacked
with drumkilla's `mtlib`; the main OS (section 3) depacks to 1,733,184 bytes with
sha256 `a351392c…ab2`, the same image elekloader's `model_samples.py` describes,
loaded at `0x40000400`. Disassembled with `m68k-linux-gnu-objdump -m m68k:cfv4e`.
The firmware itself is not in this repository and must never be committed.

**Cross-checks.** Every hook address drumkilla's M:S mods and elekloader's
`core-ms` patch falls on the routine this map names for it (table at the end).
The Model:Cycles map in Modded-Cycles (`notes/32`, `notes/54`) has the same
architecture; where an M:S address has a Cycles twin it is given as *MC*.

**Confidence.** *Read* = followed instruction by instruction. *Inferred* = from
data flow and the Cycles twin, not yet run. Nothing here has been run in an
emulator or on a unit yet.

## 1. Overview

```
UI / sequencer / MIDI ──► event queue ──► audio interrupt 0x40057ba2 (every 32 frames @ 48 kHz)
                                              │  LEN countdowns, events → per-track masks,
                                              │  sound apply, velocity gain, retrig state
                                              ▼
                                       block render 0x400586ae
                                              │ 1. sample streamer + resampler (8 voices)
                                              │ 2. declick ramps            0x400a5b28
                                              │ 3. amp envelope             0x400552a0
                                              │ 4. per-track filter         0x400a629a
                                              │ 5. sends / FX               0x40055dec
                                              ▼ 6. mix to output ring       0x4005575e
```

Block size is **32 frames** (0.667 ms at 48 kHz): every per-track buffer is
32 × int32 at `0x80002448 + 128 × voice` in SRAM. *Read.*

## 2. Events: how a trig reaches the audio side

The sequencer and live play build events and queue them; the audio interrupt
drains the queue at the start of every block (`0x40090f04` head, `0x40090f0c` /
`0x400910e8` next/free, `0x40091070` release). *Read.* Same layout as the
Cycles (MC: queue `0x4009203c`, live notes `0x4005894a`).

Event fields used by the interrupt (`a2` in `0x40057ccc..0x400580f8`), *read*:

| Offset | Meaning |
|---|---|
| +0 | event kind (2..6 are control: tempo/pattern/mute/kit change, jump table at `0x40057ce4`); others are notes |
| +4 | 1 = note on, 2 = note off |
| +8 | track 0..5 |
| +12 | source/mode: -1 = ignore, 1 = takes the velocity path in `0x400574ec` (*inferred*: live play; MC uses 2) |
| +20 | non-zero → a copy (track, note, velocity, length) is posted to queue `0x40d9aa38` (*inferred*: MIDI out) |
| +22 | velocity << 8 (0..0x7F00) |
| +28 / +31 | note (word/byte); with flag bit 16 → `0x80001b20[t] = note << 16` (pitch) and `0x40dc2434[t]` = current note |
| +40 | flags (*read* for the effect, names *inferred*): bit 7 trig (starts the voice), bit 0 without bit 7 = lock/note-only event (no restart), bit 9 arms the gate countdown and mask, bit 10 sets a per-track bit passed to the render, bit 15 (sign of the low word) retrig, bit 16 note present, bit 18 retrig repeat |
| +44 / +48 | sound pointer: +48 sound lock, +44 kit sound; else the kit's track sound at `*(0x80001ad4) + 0x1c + 116 × t` |
| +52 | note length (LEN) in musical time |
| +56 / +60 / +64 | retrig length / rate / velocity curve |
| +72 | parameter-lock block, applied by `0x4005731e` |
| +76 | next event |

What a note-on does in the interrupt, *read*:

- `0x80001aa4[t] = event+52` (LEN countdown; MC `0x800017b4`) and sets the
  track's trig bit; bit 9 also arms `0x80001abc[t]` and the gate mask
  `0x80001b0c`.
- Sound changed since the last trig → `0x4005794e` + `0x40057b60` + `0x400572e8`
  (load the 116-byte sound into the track); same sound → `0x4005724c` (refresh).
- Velocity: `0x40dc245c[t] = vel`, gain `0x40dc2450[t] = 0x40055d40(vel, sound+96)`
  = `127 − d + vel·d/127` with `d` = velocity-to-volume depth. MC: same formula.
- `0x400574ec` sets up retrig state (28 bytes at `0x40968788 + 28 × t`; rate
  table `0x40108940`, length table `0x40108b44`).

Every block the interrupt subtracts `*(0x4014555c)` (BPM × 120) from both
countdowns; reaching zero sets the track's note-off bit. *Read.* So LEN is in
the Cycles' musical time (one 16th = 5,400,000; MC notes/54).

The interrupt then packs the masks into an 11-word argument block and calls the
block render (`0x400582c6`): base `0x80001890`, then (in order) lock mask,
trig mask, restart flag, note-off mask, …, output-ring half. *Read.*

## 3. Per-track sample parameters

`0x80001890 + 66 × t` is each track's live parameter record (after smoothing,
locks and LFO). Fields the voice path reads, *read*:

| Offset | Meaning |
|---|---|
| +32 | start of the sample sub-block passed to `0x400a62dc` |
| +34 | loop on/off |
| +36 | reverse (play direction) |
| +38 | sample slot 0..2499 |
| +40 | SAMPLE START, 0..30720 (= 0..120 × 256) |
| +42 | SAMPLE LENGTH, added to START, clamped to 30720 |
| +48.. | filter parameters (passed to `0x400a629a`) |
| +52 | byte, 127 = "full" (affects the decay pick in the block loop) |

`0x400a62dc(params, frames, flag)` turns START/LENGTH into start and end frame
positions: `pos = value × frames / 30720` (multiply by `0x44444445`, the
1/7.5 reciprocal, then by 2·frames), swapping them when reversed. *Read.*

## 4. Sample slots

A table of **2,500 slots × 16 bytes at `0x404a2ad0`**, *read*:

| Offset | Meaning |
|---|---|
| +0 | pointer to 16-bit mono PCM in DDR (empty slot: `0x404ac710`, a silent buffer) |
| +4 | sample rate, u16 (default 48000) |
| +8 | length in frames (bytes / 2; empty: 248) |
| +12 | playback-rate ratio for that sample rate (from `0x400c14f8`) |

Setter `0x400a637e(slot, ptr, bytes, rate)`, getters `0x400a642c` (ptr),
`0x400a640e` (rate), `0x400a63f0` (frames), reset `0x400a644a`. The audio
loader task is `0x400a102c` ("samples", prio 5, per core-ms `tasks.s`).

## 5. Streamer and resampler: 8 voices

Eight voice records at **`0x8000cbe4 + 92 × v`** (SRAM), v = 0..7. Six are the
tracks; what drives v = 6 and 7 is *not yet known* (likely the sample-browser
preview and its crossfade partner). *Read* for the layout, *inferred* for 6–7.

- `0x400a6612` primes voice 0: on a trig it reloads the slot (`+0` start,
  `+20` end from slot +8, `+24` rate ratio from slot +12), computes the play
  window with `0x400a62dc`, and programs the sample DMA. *Read.*
- `0x400a6abc` loops v = 0..7 (`0x400a6b70..0x400a7370`). For each voice it
  starts the DMA for voice v+1 (pipeline), copies voice v's window from the
  double buffer (`0x80001040` / `0x800011a0`, staging `0x80001008`), then
  **resamples 64 points at 2× rate with a 4-tap polyphase table in SRAM at
  `0x8000a000`** (64-bit phase: `+28` fraction, `+32` integer step; pitch step
  in `+12`), decimates by a halfband filter (coefficients inline at
  `0x400a7182`) into 32 frames at `0x8000c990`, and writes them with a
  click-free gain ramp (`+16` level, curve table `0x4012061c`) to the voice's
  buffer `0x80002448 + 128 × v`. *Read.*
- Window state shared by the DMA: `0x404a2ab0..0x404a2ac8`; the DMA engine's
  descriptors at `0x80001000` / `0x80001004`. *Read.*
- Voice fields: `+4` position (frames), `+8` loop start, `+12` step (negated
  when reversing at a loop point with `+42`), `+16` gain, `+20` window end,
  `+36` read offset, `+40`/`+41` mute and fade-out flags, `+42` ping-pong,
  `+44..+75` filter memory copied in and out around the decimator. *Read* for
  use, meaning of `+8` *inferred*.

## 6. After the voices

- `0x400a5b28`: per-track declick ramp (8 bytes at `0x40dbf284 + 8 × t`):
  a trig starts a fast fade-out of the old note. *Read.*
- `0x400552a0`: per-track amp envelope on the 32-frame buffers (12 bytes at
  `0x40968238 + 12 × t`: state, level, decay step; decay table `0x401066f4`;
  hold uses the sound's +28 field and the LEN mask; starts from the velocity
  gain `0x40dc2450`). drumkilla's attack mod lives here. *Read.*
- `0x400a629a(params+48, buffer, enabled, t)` per track: multimode filter
  `0x400a5c1c` (coefficients computed from tables and interpolated over
  the block) then `0x400a5f5a`. *Read* for the call shape,
  filter type *inferred*.
- `0x40055dec`: delay/reverb sends; `0x4005575e`: mix to the output ring
  (`0x4a1cd080 + 256 × half`). duck and usb16 hook here. *Inferred.*

## 7. Where each port plugs in

| Port | Hook point | Why |
|---|---|---|
| ACID (B1) | Replace the voice's 32-frame write in `0x400a6abc` for an ACID track (same spot as stereo's `stx_voice` at `0x400a700a`), or overwrite `0x80002448 + 128 × t` right after `0x400a6abc` returns (`0x40058742`). The second needs no resampler patch and keeps the stock filter/amp after it if wanted. Note on/off from the masks passed to `0x400586ae`; note from `0x80001b20[t]`. | Voices are per-track buffers before filter/amp |
| Stretch (B4) | Same sites drumkilla uses: slot length reads `0x400a669e` / `0x400a6c14` and the window calls `0x400a66c8` / `0x400a6c30`; tempo from `0x4014555c`. | Window and step are where playback speed and position are decided |
| Chop (B6) | START per trig: write `0x80001890 + 66 × t + 40` (and +42) from a p-lock at trig time, or rewrite the event's lock block (+72) before `0x4005731e`. Live Chop: v = 6/7 if they turn out to be free voices. | START/LENGTH are already per-trig lockable |
| Arp (B7) | Event side only: build note events like `0x4005894a` does on the Cycles and requeue, as Modded-Cycles' arp does (MC notes/32). Needs the M:S twin of `0x4005894a`/`0x4008171e`. | Arp never touches audio |

## 8. Open items

1. Run the interrupt and block render in an emulator (Modded-Cycles'
   `tools/emu/seqrig.py` approach, unicorn) with one synthetic trig, to confirm
   the event-flag meanings and what drives voices 6 and 7.
2. Find the M:S twins of the Cycles live-note builder (`0x4008171e`) and
   step builder (`0x400548ce`) for the arp port.
3. Measure the CPU left per block (the Cycles' load governor notes say the
   budget is tight); ACID on a sample track replaces a resampler, so it should
   cost about the same.

## Mod hooks that confirm the map

| Address | Mod | Routine here |
|---|---|---|
| `0x400a669e`, `0x400a6c14` | stretch `str_n0/1` | slot length → window end (voice 0 / next voice) |
| `0x400a66c8`, `0x400a6c30` | stretch `str_b0/1` | `0x400a62dc` window calls |
| `0x400a69cc`, `0x400a6b1a`, `0x400a6fbc`, `0x400a7132` | modkit `mk_dma0..3` | DMA kicks in the streamer |
| `0x400a700a`, `0x400a6afc`, `0x400a6ff8`, `0x400a7112` | stereo `stx_voice`, `stx_c1..3` | resampler entry, staging copies |
| `0x400a629a`, `0x400a62dc` | stereo `stx_filt`, smpl-edit `smpl_res` | filter call, START/LENGTH → frames |
| `0x400552a0`, `0x400587c8` | stereo `stx_fade`, attack `atk_idx` | amp envelope, decay pick in the block loop |
| `0x400557d0`, `0x40055aec` | duck `duck_mix`, usb16 `fxstash` | mixer |
