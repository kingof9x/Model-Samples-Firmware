# modded-samples knob map

Generated from `knobmap/knob-map.toml` by `python knobmap/check_knobmap.py --write`. Do not edit by hand: CI fails if this file and the .toml disagree.

Kinds: **new** = a control nothing used before; **refine** = same job, more of it (finer steps, an extra value); **remap** = a different job (only SAMPLE START / SAMPLE LENGTH, only on non-sample engines). `[…]` = only in that engine / view / transport state.

## Track knobs

| Knob | Base layer | FUNC + knob |
|---|---|---|
| PITCH | stock: pitch | stock job not checked yet |
| DECAY | stock: amp decay<br>**acid** (refine): filter env and amp decay _[ACID]_ | **attack** (new): amp attack (p-lockable, LFO destination) |
| SAMPLE START | stock: sample start point<br>**smpl-edit** (refine): finer steps, waveform popup _[SMPL]_<br>**acid** (remap): env mod _[ACID]_ | stock job not checked yet |
| SAMPLE LENGTH | stock: sample length<br>**smpl-edit** (refine): finer steps, waveform popup _[SMPL]_<br>**acid** (remap): waveform saw / square _[ACID]_ | stock job not checked yet |
| CUTOFF | stock: filter cutoff | stock job not checked yet |
| RESONANCE | stock: filter resonance | stock job not checked yet |
| DELAY SEND | stock: delay send | stock job not checked yet |
| REVERB SEND | stock: reverb send | stock job not checked yet |
| LFO SPEED | stock: LFO speed | stock job not checked yet |
| VOLUME + DIST | stock: volume and distortion<br>**acid** (refine): volume, stock distortion as 303 drive _[ACID]_ | stock job not checked yet |
| SWING | stock: swing | stock job not checked yet |
| CHANCE | stock: trig chance | stock job not checked yet |

## Keys

| Control | Who uses it |
|---|---|
| `FUNC` | stock: hold for the FUNC layer of keys and knobs<br>**latching-mute** (refine): a short tap leaves latched mute mode _[latched-mute]_ |
| `FUNC+PAD` | stock: mute a track (held FUNC) |
| `FUNC+PAGE` | stock: pattern page / length menu |
| `FUNC+RETRIG` | stock: open Retrig Setup ⚠ verify |
| `FUNC+TRACK` | stock: open Track Setup<br>**modkit** (refine): opens Track Setup on the last row / mod page (when Last Page is ON) |
| `FUNC+TRIG` | stock: trigless (lock) trig _[grid]_ |
| `LEVEL_DATA(push)` | **smpl-edit** (new): pin the popup open _[smpl-popup]_ |
| `PAD` | **latching-mute** (refine): mutes / unmutes without holding FUNC _[latched-mute]_<br>**step-rec** (refine): note for that track into the current step _[step-rec]_ |
| `PAGE` | stock: next pattern page<br>**smpl-edit** (refine): hold for x128 zoom _[smpl-popup]_ |
| `PLAY` | stock: play / pause<br>**step-rec** (refine): skip a step _[step-rec]_ |
| `REC` | stock: grid recording on/off |
| `REC(double)` | **step-rec** (new): enter / leave step record _[stopped]_ |
| `REC+PLAY` | stock: live recording |
| `RETRIG+PAD` | stock: retrig the track ⚠ verify |
| `RETRIG+TRIG` | stock: retrig a chromatic note _[keyboard]_ ⚠ verify<br>**live-chop** (new): trigs 1-8 pick a move, 9-16 a rate, while held _[grid, playing]_ ⚠ verify<br>**arp** (refine): held notes arpeggiate instead of retrig _[keyboard]_ |
| `STOP` | stock: stop<br>**step-rec** (refine): step back _[step-rec]_ |
| `TRACK+FUNC` | **latching-mute** (new): hold TRACK, tap FUNC: latch mute mode |
| `TRIG` | stock: place or remove a trig; hold + knob = p-lock _[grid]_<br>stock: play notes chromatically _[keyboard]_ ⚠ verify<br>**step-rec** (refine): note into the current step _[step-rec]_<br>**trig-hold** (refine): release within 500 ms (was 200 ms) removes the trig _[grid]_ |
| `TRIG(hold)+PAGE` | **trig-preview** (new): sound the held step _[grid, stopped]_ |

## Encoder

| Control | Who uses it |
|---|---|
| `FUNC+LEVEL_DATA` | stock: fast value change |
| `LEVEL_DATA` | stock: track level, or the value in a menu<br>**smpl-edit** (refine): zoom x1 to x4096 _[smpl-popup]_ |

## Menus

| Control | Who uses it |
|---|---|
| `CONFIG/DEVICE/USB MODE` | stock: A+M or MID<br>**usb16** (refine): adds A16 (16 channels) between A+M and MID |
| `CONFIG/Mods` | **modkit** (new): the mods' device-wide settings page |
| `CONFIG/Mods/Last Page` | **modkit** (new): FUNC + TRACK reopens the last Track Setup row |
| `CONFIG/Mods/TX-6` | **tx6-map** (new): OFF / ON |
| `CONFIG/Mods/Upload` | **stereo** (new): MON / ST upload |
| `RETRIG SETUP/Arp` | **arp** (new): UP / DOWN / UPDN / RAND / PLAY / OFF ⚠ verify |
| `RETRIG SETUP/Oct` | **arp** (new): 1 to 4 octaves ⚠ verify |
| `TEMPO/BPM` | stock: tempo 30 to 300 BPM<br>**tempo-max** (refine): range 30 to 546 BPM |
| `TRACK SETUP/Chan` | **stereo** (new): ST / MONO per track |
| `TRACK SETUP/Chop` | **chop** (new): Slices, Detect, Amount, Style, Seed, Commit |
| `TRACK SETUP/Duck` | **duck** (new): Src / Amt / Rel |
| `TRACK SETUP/Engine` | **acid** (new): SMPL / ACID |
| `TRACK SETUP/Strch` | **stretch** (new): stretch page |
| `TRACK SETUP/Strch/Algo` | **auto-stretch** (new): AKAI / CLEAN |
| `TRACK SETUP/Strch/BPM` | **auto-stretch** (new): loop BPM, from filename, editable |
| `TRACK SETUP/Strch/Bars` | **auto-stretch** (new): 1, 2, 4, 8, 16 bars |
| `TRACK SETUP/Strch/Cyc` | **stretch** (new): cycle 20 to 2000 frames |
| `TRACK SETUP/Strch/Keep` | **auto-stretch** (new): keep length for chromatic one-shots |
| `TRACK SETUP/Strch/Len` | **stretch** (new): 1 to 128 sixteenths |
| `TRACK SETUP/Strch/Play` | **stretch** (new): STD / STR / BPM<br>**auto-stretch** (refine): adds AUTO |
| `TRACK SETUP/Strch/Time` | **stretch** (new): 25 to 400 % |
| `TRACK SETUP/Strch/When` | **stretch** (new): PRE / POST sample start and length |
| `TRACK SETUP/Zero` | **smpl-edit** (new): zero-crossing snap OFF / ON |

## MIDI

| Control | Who uses it |
|---|---|
| `CH1 CC1-31` | **tx6-map** (new): TX-6 faders, knobs, buttons to the six tracks |

## Mods

| Mod | Source | Status | Phase | Controls |
|---|---|---|---|---|
| modkit — modkit (menu and settings base) | drumkilla | existing | — | 3 |
| latching-mute — Latching track mute | drumkilla | existing | — | 3 |
| trig-preview — Trig preview | drumkilla | existing | — | 1 |
| browser-scroll — Scroll long names | drumkilla | existing | — | none (display only) |
| usb16 — 16-channel USB audio | drumkilla | existing | — | 1 |
| attack — Amp attack | drumkilla | existing | — | 1 |
| stereo — Stereo samples | drumkilla | existing | — | 2 |
| stretch — Time-stretch | drumkilla | existing | — | 6 |
| smpl-edit — Sample edit | drumkilla | existing | — | 6 |
| duck — Sidechain duck | drumkilla | existing | — | 1 |
| acid — ACID track engine (Open303) | modded-samples | in-progress | B1-B3 | 5 |
| auto-stretch — AUTO stretch (filename BPM / bars) and CLEAN algorithm | modded-samples | planned | B4 | 5 |
| chop — Chop (sequenced, saved with the pattern) | modded-samples | planned | B6 | 1 |
| live-chop — Live Chop (held, performance) | modded-samples | planned | B6 | 1 |
| step-rec — Step record (port) | modded-cycles | planned | B5 | 5 |
| trig-hold — Easier trig removal (port) | modded-cycles | planned | B5 | 1 |
| tempo-max — Tempo up to 546 BPM (port) | modded-cycles | planned | B5 | 1 |
| boot-logo — modded-samples boot animation | modded-samples | in-progress | B5 | none (display only) |
| fast-audio — Fast audio (port from the Cycles) | drumkilla | planned | B5 | none (display only) |
| arp — Arpeggiator (port) | modded-cycles | planned | B7 | 3 |
| tx6-map — TX-6 map | modded-samples | planned | B7 | 2 |
