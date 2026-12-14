# TX-6 map: the TX-6 as a mixer for the Model:Samples

Part of the B7 step of the [modded-samples plan](https://claude.ai/artifact/T77TbH64AYbMyePxiziVVQ). The TX-6's
faders mix the Model:Samples' six tracks, its knobs drive each track's filter and sends, its track buttons mute,
over a direct USB cable (Model:Samples mini-USB to TX-6 USB-C, no computer, no iPad).

**State:** the mapping runs on a PC (`make` in this folder: tests, plus a tool that replays a TX-6 recording and
prints what the Model:Samples would do). Nothing runs on the Model:Samples yet. Two things are not known yet and
decide the rest; both are tested on stock firmware with [TEST-PROCEDURE.md](TEST-PROCEDURE.md):

1. **Exactly what your TX-6 (firmware 1.3.3) sends.** The [Web MIDI monitor](monitor/tx6-midi-monitor.html)
   records it.
2. **Whether the TX-6's USB host mode talks MIDI to the Model:Samples.** This is the gate for the whole mod. If it
   does not, the fallback is a USB MIDI host box or a BLE MIDI adapter on the Model:Samples' MIDI IN (with the same
   mod), which you ruled out for now.

## What the TX-6 sends in controller mode

| Control | Message | Source | Status |
| --- | --- | --- | --- |
| Faders 1-6 | CC 1-6, channel 1 | TE guide, MIDI reference | Documented. **Direction unverified:** darnfish's decode reads the fader at the bottom as 127 |
| Upper knobs 1-6 | CC 7-12, ch 1 | TE guide | Documented |
| Middle knobs 1-6 | CC 13-18, ch 1 | TE guide | Documented |
| Lower knobs 1-6 | CC 19-24, ch 1 | TE guide | Documented |
| Track buttons 1-6 | CC 25-30, ch 1 | TE guide | Documented. darnfish: 127 on press, 0 on release (momentary). **Unverified on 1.3.3** |
| Encoder turn | CC 31, ch 1, "-64 to +63" | TE guide | darnfish: 1 per click right, 127 per click left (two's complement). **Fast turns unverified** (TE's range suggests bigger steps) |
| Encoder press | CC 32, ch 1 | TE guide | Documented |
| FX I, FX II, SHIFT, AUX, CUE | CC 33-37, ch 1 | TE guide | Documented. Momentary per darnfish |
| SHIFT + control | ? | none | **Unknown**: does SHIFT change what faders and knobs send? |
| MIDI clock | over USB only, not BLE | TE support article | Documented. Whether it sends clock in controller mode: **unverified** |
| Output channel | always channel 1 | TE guide, TE support | Documented; no setting found to change it |
| How to enter controller mode on 1.3.3 | ? | not in the guide text we could read | **Unverified**: find it in the TX-6 menu |

Sources: [TE TX-6 guide, MIDI reference](https://teenage.engineering/guides/tx-6),
[TE support: TX-6 wireless BLE MIDI](https://support.teenage.engineering/hc/en-us/articles/7371168872220-TX-6-wireless-ble-bluetooth-midi),
[TX-6 OS release notes](https://teenage.engineering/downloads/tx-6),
[darnfish/tx-6-midi-events](https://github.com/darnfish/tx-6-midi-events) (community decode over BLE, January 2023,
TX-6 firmware of that time).

Release notes that matter here: 1.1.4 fixed USB MIDI host mode; 1.2.5 set the MIDI CC range to 0-127;
1.2.10 added USB audio host mode (TE's own CM-15); 1.3.0 added "a MIDI CC knob function" (not documented in the
guide text we could read: worth a look on your unit, it might let a knob send any CC). Your 1.3.3 (+1) only changed
USB audio stability and bootloader security.

## What the Model:Samples listens to

Track parameters on each track's MIDI channel (SETTINGS > MIDI > IN CHAN > T1-6 IN). From the manual's Appendix A, as
listed on [midi.guide](https://midi.guide/d/elektron/model-samples/) (to cross-check against the manual on your unit):
TRACK LEVEL 95, MUTE 94, PAN 10, PITCH 16, DECAY 80, SAMPLE START 19, SAMPLE LENGTH 20, CUTOFF 74, RESONANCE 71,
VOLUME+DIST 7, DELAY SEND 12, REVERB SEND 13, SWING 15, CHANCE 14, LFO SPEED 102.

Why a mod is needed at all: the TX-6 sends everything on channel 1 with its own CC numbers, while the Model:Samples
wants one channel per track and different CC numbers. On stock firmware, with T1 IN on channel 1, the TX-6 would
scramble track 1 (its CC 7 is track 1's VOLUME+DIST, CC 10 is PAN, CC 16 is PITCH...). The test procedure uses exactly
that collision to prove the USB link works before any mod exists.

## The mapping

Default layout **MIX**:

| TX-6 control | Model:Samples, track N = TX-6 channel N |
| --- | --- |
| Fader N | TRACK LEVEL of track N (the mixer level; VOLUME+DIST stays on the knob) |
| Upper knob N | CUTOFF |
| Middle knob N | DELAY SEND |
| Lower knob N | REVERB SEND |
| SHIFT + fader N | PAN |
| SHIFT + upper / middle / lower knob N | RESONANCE / DECAY / PITCH |
| Track button N | mute track N (toggles on press; release does nothing) |
| Encoder | tempo, 1 BPM per click |
| SHIFT + encoder | pattern, one per click |
| Encoder press | play / stop |
| FX I, FX II, AUX, CUE | reserved, swallowed (nothing happens) |

Alternative layout **PERF**: knobs PITCH / DECAY / CUTOFF; SHIFT + knobs SAMPLE START / SAMPLE LENGTH / RESONANCE;
faders, buttons and encoder as MIX.

The SHIFT rows only work if SHIFT on the TX-6 still sends the same CCs for faders and knobs (step 12 of the monitor
test tells us). If it does not, the SHIFT rows are dropped.

Rules the mod follows:

* **It only takes what is the TX-6's:** control changes on the TX-6 channel (default 1), CC 1 to 37. Everything else
  (notes, other CCs, other channels, clock, program change) goes on to the stock OS unchanged, so a keyboard or a DAW
  on the same port still works.
* **It swallows what it takes**, so the stock OS never sees the TX-6's CCs and track 1 is not scrambled.
* **Pickup:** JUMP (default: the parameter jumps to the TX-6 control) or CATCH (nothing happens until the control
  passes the parameter's current value, so no jumps after a pattern change).
* **Fader direction:** NORM or INV, set from what the monitor test finds.

## Where it sits on the Model:Samples

* **Knob rules:** no Model:Samples knob or FUNC layer changes. It is rule 1 ("menus first"). `docs/knob-map.md` entry:
  "TX-6 map: SETTINGS > MIDI > TX-6 page; no knob, no FUNC layer, no key combination".
* **Menu** (a modkit page, like drumkilla's Track Setup pages), global, saved with the settings:

  ```
  TX-6
    MAP   MIX        OFF / MIX / PERF
    CHAN  1          the TX-6's channel, 1-16
    PICK  JUMP       JUMP / CATCH
    FDIR  NORM       NORM / INV
  ```

* **Where in the OS:** one hook at the start of the MIDI input handler, before the stock CC handling, for messages
  from USB (and the MIDI IN port, for the BLE or host-box fallback). Each TX-6 message becomes a stock call: a track
  parameter change as if it had arrived on that track's channel, the stock mute, tempo and transport functions. The
  Model:Samples screen and LEDs then show the change as if you had turned the knob. The mod also reads each
  parameter's current value from the OS for CATCH, and the OS's own mute state for the buttons.
* **Settings the Model:Samples needs** (stock): SETTINGS > MIDI > PORTS > INP FROM = USB (or M+U); FILTER > RCV CC on.

## Files

```
src/tx6_map.h, .c          the mapping, portable C99 (no heap, no floats, no OS calls)
tests/test_tx6.c           mapping tests
tests/sample-recording.csv an example recording in the monitor's CSV format
harness/tx6_replay.c       replays a monitor CSV and prints what the Model:Samples would do
monitor/tx6-midi-monitor.html  the Web MIDI monitor (open it in Chrome or Edge)
TEST-PROCEDURE.md          what to do with your TX-6 and Model:Samples, on stock firmware
```

```sh
cd tx6map
make                                    # tests, then replays tests/sample-recording.csv
build/tx6_replay your-recording.csv     # options: --layout perf, --catch, --invert-faders, --channel N
```

## What the device port still needs

Needs the Windows workstation (WSL2 toolchain), your stock `model-samples_OS1.13.syx`, and the modkit / elekloader.

1. The test results (what the TX-6 sends; whether direct USB MIDI works). If direct USB fails, stop and decide on a
   fallback.
2. Find in OS 1.13: the MIDI input dispatcher (USB and DIN), the CC-to-parameter handler and how it picks the track
   from the channel, the mute, tempo, pattern-change and play/stop functions, and where the current track parameter
   values live.
3. Add the TX-6 page to the modkit settings, then wire `tx6_map_feed()` behind the input hook.
4. Prove in emulation with the recording from your TX-6, then on your unit.
