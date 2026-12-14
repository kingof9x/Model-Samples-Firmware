# Arp: the retrig becomes an arpeggiator

Part of the B7 step of the [modded-samples plan](https://claude.ai/artifact/T77TbH64AYbMyePxiziVVQ).
Ported from the [Modded Cycles](https://github.com/18nelli18/Modded-Cycles) arpeggiator (MIT, see
[NOTICE.md](NOTICE.md)), which is tested on Model:Cycles hardware.

**State:** the note-order logic runs on a PC and matches the Modded Cycles original note for note. Nothing runs on
the Model:Samples yet: that needs the Model:Samples OS 1.13 hook addresses, found with the disassembler on the
Windows workstation (see [What the device port still needs](#what-the-device-port-still-needs)).

## What it does

Hold **RETRIG** (or turn **A.ON** on) and hold several notes on a track: they play one after another at the retrig
rate **RTE**. With one note held it is the retrig you know. Add or release notes while it plays: the rhythm keeps
going. It stops when you let go of the last note.

| ARP | Order of the notes |
| --- | --- |
| UP | lowest to highest, then again (default) |
| DOWN | highest to lowest |
| UPDN | up then down, without playing the top and bottom notes twice |
| RAND | a held note at random, never the same twice in a row |
| PLAY | in the order you pressed the keys |
| OFF | the stock retrig: the last note pressed repeats |

**OCT** 1 to 4 adds the same notes one, two or three octaves higher after the first octave (never above note 127).

**Rates** are the stock retrig rates, so nothing new to learn: RTE 1/1, 1/2, 1/3, 1/4, 1/5, 1/6, 1/8, 1/10, 1/12,
1/16, 1/20, 1/24, 1/32, 1/40, 1/48, 1/64, 1/80. 1/16 is one note per step, 1/32 two per step, 1/12 and 1/24 are
triplets. The stock **LEN** and **FAD** settings still shape each note, because each arp note is a stock retrig
repeat with a different pitch. (Rate list from the Model:Samples manual's RETRIG SETUP section; the exact list on
OS 1.13 is to be read off the device.)

## Where it sits on the Model:Samples

All settings live in the stock **RETRIG SETUP** menu (**FUNC + RETRIG**). That menu today has RTE, LEN, FAD and A.ON;
the arp adds two lines under them:

```
RETRIG SETUP
  RTE   1/16
  LEN   1/16
  FAD   0
  A.ON  OFF
  ARP   UP        <- new: UP DOWN UPDN RAND PLAY OFF
  OCT   1         <- new: 1 to 4
```

* **Saved with the pattern, per track**, like RTE and LEN. One spare byte of the pattern's track data holds both
  (bits 0-2 mode, bits 3-4 octaves - 1). 0 means UP, 1 octave, which with one note held is the stock retrig, so
  every existing project plays exactly as before. The stock OS ignores the byte, so projects saved with the mod still
  open on stock firmware.
* **Knob rules:** no knob changes. The arp is menu rule 1 ("menus first"): it costs no knob and no FUNC layer.
  It claims no key combination either: it rides on the stock RETRIG key and A.ON. It goes in `docs/knob-map.md` as
  "Arp: RETRIG SETUP menu, lines ARP and OCT; no knob, no FUNC layer".
* **Which notes it arpeggiates:** the notes played live on one track. On the Model:Samples that is the
  **TRIG** keys in CHROMATIC mode (the default mode, active track) and an external keyboard on the AUTO channel.
  The T1-T6 pads each play a different track, so pressing several pads gives six single-note retrigs, as stock.
  Whether stock RETRIG already works on the chromatic TRIG keys is the first thing to check on the device (test
  below); if it does not, A.ON is the way in.
* **Live recording** (REC + PLAY): Modded Cycles records the notes the arp plays, one by one, each on its own step.
  That part is ported in the device step, not here, because it is all OS message plumbing. Limit, as on the Cycles:
  one note per step, so above 1/16 only the last note of each step is kept.
* **Engines:** works on every track whatever plays it: samples, and the ACID engine once B3 lands (ACID slides come
  from trig length, so an arp on an ACID track is a 303-style run).

## Files

```
src/arp_core.h, .c     the arp, portable C99: no heap, no floats, no OS calls; bounded work per call
harness/arp_sim.c      PC harness: plays a script, prints the notes, renders a WAV
scripts/*.txt          example scripts (chord, every mode, DnB triplet roll, rate sweep, PLAY order)
tests/test_arp.c       the documented orders + a differential test against the Modded Cycles original
tests/mc_reference.c   the Modded Cycles note-order code with its OS calls cut, for that test
```

## Run it on a PC

```sh
cd arp
make          # runs the tests, then renders every script to build/renders/*.wav (+ a .txt note list)
```

Needs a C compiler and make. On Windows: WSL2 Ubuntu and `sudo apt install build-essential`. Expected test output:
`OK: 2059 checks, 0 failed`.

Write your own scripts (format at the top of `harness/arp_sim.c`):

```
bpm 120
rate 1/16
mode up
oct 2
0 on 60 64 67      # press C, E, G at step 0
16 mode rand       # change a setting while holding
32 off 60 64 67
```

```sh
build/arp_sim scripts/my-run.txt -o build/renders/my-run.wav
```

The WAV uses a plain saw only so you can hear order and rhythm. On the device each note is your sample (or ACID) at
that pitch.

## How it hooks into the OS (same design as Modded Cycles)

The stock retrig keeps the rhythm; the arp only chooses pitches. Three hooks, all on the audio side except the menu:

1. **Note filter**, at the start of the audio side's note-event handling, for live-played notes with the retrig flag:
   the first note goes through (stock retrig starts, `ARP_START`); later notes join the list and the event is
   dropped (`ARP_ABSORB`); a release drops the event unless it was the last note (`ARP_STOP`: rewrite it to the note
   sounding now, and the OS stops the retrig as stock). `ARP_PASS`: leave the event alone.
2. **Repeat**, where the retrig copies its kept note event for each repeat: after the copy, set the note to
   `arp_next()`.
3. **Menu**, at the end of the RETRIG SETUP menu constructor: two more lines that read and write the spare byte, and
   pass it to the audio side at once (Modded Cycles learned on hardware that the audio side reads a different copy of
   the pattern than the menu writes, so the setting has to be handed over: notes/32 section 10).

Cost on the Model:Cycles, measured in emulation: 19 instructions per sequencer note, 89 per live note, about 236 per
repeat, about 1,400 at worst (12 notes on 4 octaves, UP), about 1.3% of one audio block and only in the block where a
repeat falls. Same CPU as the Model:Samples (ColdFire MCF54415), so expect the same.

## What the device port still needs

Needs the Windows workstation (WSL2 toolchain), the stock `model-samples_OS1.13.syx` that you supply, and the
drumkilla modkit / elekloader linker. In order:

1. **Find the Model:Samples OS 1.13 addresses** for each hook. The Model:Cycles and Model:Samples OSes are built from
   one codebase (Modded Cycles can cross-flash its Cycles OS onto a Model:Samples), so look for the same shapes:
   the `RetrigPadsMenuView` class and its "Retrig Setup" string, the retrig state table and repeat handler in the
   audio event loop, the note-event filter entry. Modded Cycles' `notes/32-arpegiateur.md` lists every Model:Cycles
   address to start from. The Model:Samples menu has one more line (FAD), so its constructor differs.
2. **Find a spare byte** in the Model:Samples pattern track struct that load and save copy verbatim and nothing else
   reads (the Cycles uses track byte +512). Check against drumkilla's mods so nothing else claims it.
3. **Find code space**: elekloader places code for us; check it against the other modded-samples mods.
4. **Wire** `arp_core` behind three thin hook functions (m68k, `-mcpu=54415`), plus the live-rec plumbing.
5. **Prove in emulation** (Modded Cycles' `tools/emu` approach) that the hook replays the instructions it replaces,
   then the same sequences as `make test`, then on your unit.

## Device checks you can do now, on stock firmware

These tell us how the arp will be played; nothing to flash:

1. **FUNC + RETRIG**: write down the lines and their order (expected RTE, LEN, FAD, A.ON).
2. Active track in CHROMATIC mode: hold **RETRIG** and press one **TRIG** key. Does that note retrig? Then hold two
   TRIG keys: which one repeats?
3. Turn **A.ON** on and repeat step 2 without holding RETRIG.
4. If you have a MIDI keyboard: play on the AUTO channel with A.ON on. Does it retrig?
