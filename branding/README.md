# modded-samples boot logo

![final frame](out/boot_logo_final.png)

Animated preview: [`out/boot_logo.gif`](out/boot_logo.gif) (real speed, 20 ms a frame).
Storyboard: [`out/boot_logo_storyboard.png`](out/boot_logo_storyboard.png).

**Design.** Six rounded bars, one per Model:Samples track, shaped like a sample's waveform, grow from a centre line
one after another. A one-pixel playhead sweeps across them (a sample playing). Then `modded-samples` types itself
underneath. Same length as the stock animation (80 frames of 20 ms, then the stock 10-tick ending: 1.7 s), so boot
is no slower. The design is our own; only the letter font comes from Modded Cycles (see notes).

```sh
python branding/gen_boot_logo.py          # regenerate everything in out/ (previews need: pip install pillow)
python branding/gen_boot_logo.py --check  # CI: the committed .bin / .inc match the model
```

To change the design, edit the constants at the top of `gen_boot_logo.py` (bar heights, timing, text) and rerun.

## Files in `out/`

| File | What |
|---|---|
| `boot_logo_final.png`, `boot_logo.gif`, `boot_logo_storyboard.png` | PC previews (6x / 4x / 2x pixels, OLED-style colours) |
| `boot_logo_1x.png` | the last frame, 128 x 64, 1 pixel per pixel |
| `boot_logo_final.txt` | the last frame as `#` / `.` text, easy to diff |
| `boot_logo_final.bin` | the last frame in the OS screen-buffer format (1,024 bytes) |
| `boot_logo_frames.bin` | all 80 frames in that format (80 x 1,024 bytes), for the emulator proof |
| `boot_logo_data.inc` | GNU as data for the m68k port: constants, bar heights per frame, playhead x, text columns |

## How Modded Cycles does it (research, Modded Cycles @ 2594419, notes/39)

- The stock OS already plays a boot animation in its own small task (random rounded tiles, 80 frames x 20 ms) while
  the main task loads the project. The main task **waits** for it (semaphore) before showing the normal screen.
- Modded Cycles' `boot-anim` tweak **rewrites that task's body in place** (Cycles OS 1.13: `0x40053a6c..0x40053e74`,
  1,032 bytes; its version uses 690). No free space, no extra boot time, the bootstrap and the startup menu
  (FUNC at power-on) are untouched.
- It is hand-written ColdFire assembly (`tools/machines/boot_anim/boot_anim.S`, linked at the body's address),
  with the geometry and letter columns generated into `anim.inc` / `anim_data.inc` by `tools/gen_boot_anim.py`,
  which also keeps a Python model of every frame.
- The contract it keeps: clear the screen (`0x4008e6ba`), add the 2-tick timer (`0x40002144` with `0x400539b8`),
  per frame get the draw buffer (`0x4008e728`), clear and draw, wait for the tick (`0x40001aca`), flush
  (`0x4008e622`, sends only changed 8x8 blocks and swaps buffers); then 10 ticks, signal `0x40a78620`, remove the
  timer, wait forever.
- **Screen format:** 128 x 64, ST7565-type controller on DSPI1, two 1,024-byte buffers, column by column, 8 bytes
  per column, pixel (x, y) = bit `7 - (y & 7)` of byte `x*8 + y/8`, and **y counts from the bottom**. Their first
  hardware test came out upside down because of that; `gen_boot_logo.py` writes the buffer the corrected way and
  its self-test pins the convention.
- Proof: `tools/emu/test_boot_anim.py` runs the real OS display code in the unicorn emulator, replays every SPI
  word on a screen model and compares all 80 frames to the Python model, pixel for pixel.

## Porting to the Model:Samples (part of B5, needs B2)

All addresses above are **Model:Cycles** OS 1.13. The Model:Samples OS 1.13 shares the codebase, but its addresses
differ (for example the firmware-write routine is `0x40092304` on the Cycles and `0x40091488` on the Samples), so:

1. With the stock `model-samples_OS1.13.syx` on the dev machine (never committed), find the Samples' animation task:
   the function that creates a priority-7 task whose body starts `lea -128(sp),sp` (`4fefff80`) and is referenced by
   a single `pea (body,pc)`. Find the matching timer, semaphore, get-buffer, flush and blank routines by their
   byte patterns from the Cycles image. Record them in a `boot_logo.ld` / address table, with the stock bytes
   checked by the build like `gen_boot_anim.py` does.
2. Confirm the Samples' screen uses the same buffer format and orientation (run the OS's own text routine in the
   emulator, as notes/39 section 2 does with the big "7").
3. Write `boot_logo.S`: Modded Cycles' frame loop and ending kept as they are; the square routine replaced by a
   bar fill (simpler: rectangles from `bar_h[bar][frame]`) and an XOR column for the playhead. The text routine and
   `txt_cols` format are unchanged. Budget: the stock body's size (1,032 bytes on the Cycles).
4. Emulator proof: the frames seen on the screen model equal `out/boot_logo_frames.bin`, and the ending makes the
   same calls in the same order as stock.
5. Device test (Callum): logo right way up, text readable, normal screen after about the same delay,
   FUNC at power-on still opens the startup menu.
