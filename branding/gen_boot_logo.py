#!/usr/bin/env python3
"""modded-samples boot animation: the model, the PC preview and the data a firmware port needs.

The Model:Samples screen is 128 x 64, one colour. At power-on the stock OS runs a small animation task (80 frames,
one every 20 ms) while the main task loads the project. Modded Cycles' `boot-anim` tweak rewrites that task's body in
place (notes/39 in github.com/18nelli18/Modded-Cycles); this file is the same idea with a modded-samples design:

  * six rounded bars, one per Model:Samples track, shaped like a sample's waveform, grow out of a centre line one by
    one with a small overshoot;
  * a one-pixel playhead sweeps across them, inverting what it passes (a sample "playing");
  * "modded-samples" types itself underneath, one letter every two frames;
  * the last frame holds; then the stock ending (10 ticks, signal, timer removed) as in the original task.

Same frame count (80) and frame rate (20 ms) as stock, so boot does not take longer.

    python branding/gen_boot_logo.py            writes the previews and data into branding/out/
    python branding/gen_boot_logo.py --check    only checks that branding/out/ is up to date (CI)

Preview files need Pillow (`pip install pillow`); the model, the .bin and the .inc need only the standard library.

Font: the 14-row lowercase font of Modded Cycles' gen_boot_anim.py (MIT, (c) 2026 18nelli18 and Modded-Cycles
contributors), with 'a' and 'p' added in the same style. See branding/THIRD-PARTY-NOTICES.md.
"""
from __future__ import annotations

import argparse
import hashlib
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
OUT = HERE / "out"
W, H = 128, 64

# --- timing, in 20 ms frames -------------------------------------------------------------------------------------
NF = 80                      # frames, as stock; then the stock 10-tick ending
BAR_START = (4, 7, 10, 13, 16, 19)   # frame each bar starts growing (track 1..6)
GROW = (0.25, 0.6, 0.9, 1.12, 1.05)  # height fraction per frame while growing, then 1.0 (small overshoot)
SWEEP = 28                   # playhead enters at this frame ...
SWEEP_END = 39               # ... and leaves after this one
TYPE = 40                    # first letter; then one letter every 2 frames

# --- geometry ----------------------------------------------------------------------------------------------------
BAR_W, BAR_GAP = 4, 2
HEIGHTS = (8, 20, 34, 24, 14, 6)     # final bar heights (even), a sample's envelope
LOGO_W = len(HEIGHTS) * BAR_W + (len(HEIGHTS) - 1) * BAR_GAP   # 34
LOGO_TOP, LOGO_H = 5, 36
LX = (W - LOGO_W) // 2
CY = LOGO_TOP + LOGO_H // 2          # centre line of the bars

TEXT = "modded-samples"
TROWS, SPACING = 14, 1
FONT = {
    "m": ["", "", "", "#########.", "##########", "##..##..##", "##..##..##", "##..##..##", "##..##..##",
          "##..##..##", "##..##..##"],
    "o": ["", "", "", ".#####.", "#######", "##...##", "##...##", "##...##", "##...##", "#######", ".#####."],
    "d": [".....##", ".....##", ".....##", ".######", "#######", "##...##", "##...##", "##...##", "##...##",
          "#######", ".######"],
    "e": ["", "", "", ".#####.", "#######", "##...##", "#######", "#######", "##.....", "#######", ".######"],
    "-": ["", "", "", "", "", "", "#####", "#####"],
    "s": ["", "", "", ".#####", "######", "##....", "#####.", ".#####", "....##", "######", "#####."],
    "l": ["##"] * 11,
    # added for modded-samples, same 2-pixel strokes and 3-row descender as 'y' in the original
    "a": ["", "", "", ".#####.", "######.", ".....##", ".######", "#######", "##...##", "#######", ".######"],
    "p": ["", "", "", "######.", "#######", "##...##", "##...##", "##...##", "##...##", "#######", "######.",
          "##.....", "##.....", "##....."],
}


def text_columns():
    """16-bit columns (bit TROWS-1 = top row) and the column where each letter ends."""
    cols, ends = [], []
    for i, ch in enumerate(TEXT):
        g = FONT[ch]
        width = max(len(r) for r in g)
        for x in range(width):
            v = 0
            for y, row in enumerate(g):
                if x < len(row) and row[x] == "#":
                    v |= 1 << (TROWS - 1 - y)
            cols.append(v)
        ends.append(len(cols))
        if i < len(TEXT) - 1:
            cols.extend([0] * SPACING)
    return cols, ends


COLS, ENDS = text_columns()
TX0 = (W - len(COLS)) // 2
TY0 = LOGO_TOP + LOGO_H + 5


# --- model: frame f as H rows of W pixels, y = 0 at the TOP (as you look at the screen) ---------------------------

def bar_height(k: int, f: int) -> int:
    d = f - BAR_START[k]
    if d < 0:
        return 0
    frac = GROW[d] if d < len(GROW) else 1.0
    h = int(round(HEIGHTS[k] * frac / 2)) * 2
    return min(max(h, 2), LOGO_H)


def _bar(img, x0, h):
    """Vertical bar, width BAR_W, height h centred on CY; corners rounded by one pixel when tall enough."""
    if h <= 0:
        return
    y0 = CY - h // 2
    for i in range(BAR_W):
        inset = 1 if (h >= 6 and i in (0, BAR_W - 1)) else 0
        for y in range(y0 + inset, y0 + h - inset):
            img[y][x0 + i] = 1


def frame(f: int):
    img = [[0] * W for _ in range(H)]
    for k in range(len(HEIGHTS)):
        _bar(img, LX + k * (BAR_W + BAR_GAP), bar_height(k, f))
    if SWEEP <= f <= SWEEP_END:      # playhead: one column, logo height, inverting
        px = LX - 2 + round((f - SWEEP) * (LOGO_W + 3) / (SWEEP_END - SWEEP))
        for y in range(LOGO_TOP, LOGO_TOP + LOGO_H):
            img[y][px] ^= 1
    if f >= TYPE:
        n = min((f - TYPE) // 2 + 1, len(TEXT))
        for c in range(ENDS[n - 1]):
            for r in range(TROWS):
                if COLS[c] >> (TROWS - 1 - r) & 1:
                    img[TY0 + r][TX0 + c] = 1
    return img


def frames():
    return [frame(f) for f in range(NF)]


# --- the OS screen buffer format ---------------------------------------------------------------------------------
# Model:Cycles OS 1.13 (notes/39 section 2), assumed the same on the Model:Samples until B2 confirms it:
# 1024 bytes, column by column, 8 bytes per column; OS pixel (x, y) is bit 7 - (y & 7) of byte x*8 + y/8, and
# the OS counts y from the BOTTOM. So the pixel seen at row r (from the top) is OS y = 63 - r.

def to_os_buffer(img) -> bytes:
    buf = bytearray(1024)
    for r in range(H):
        y = 63 - r
        for x in range(W):
            if img[r][x]:
                buf[x * 8 + y // 8] |= 1 << (7 - (y & 7))
    return bytes(buf)


def from_os_buffer(buf: bytes):
    img = [[0] * W for _ in range(H)]
    for x in range(W):
        for y in range(H):
            if buf[x * 8 + y // 8] >> (7 - (y & 7)) & 1:
                img[63 - y][x] = 1
    return img


def asm_include() -> str:
    """Geometry and data for a boot_anim.S port, in the style of Modded Cycles' anim.inc / anim_data.inc."""
    consts = dict(NF=NF, NBARS=len(HEIGHTS), BAR_W=BAR_W, BAR_GAP=BAR_GAP, LX=LX, CY=CY, LOGO_TOP=LOGO_TOP,
                  LOGO_H=LOGO_H, NGROW=len(GROW), SWEEP=SWEEP, SWEEP_END=SWEEP_END, TYPE=TYPE, NLET=len(TEXT),
                  TX0=TX0, TY0=TY0, TROWS=TROWS)
    s = ["/* Written by branding/gen_boot_logo.py. Do not edit. */"]
    s += [f"\t.equ\t{k}, {v}" for k, v in consts.items()]
    # bar heights per frame: NBARS x NF bytes, so the asm needs no fractions
    s.append("bar_h:\t/* [bar][frame] */")
    for k in range(len(HEIGHTS)):
        s.append("\t.byte\t" + ", ".join(str(bar_height(k, f)) for f in range(NF)))
    s.append("sweep_x:\t.byte\t" + ", ".join(
        str(LX - 2 + round((f - SWEEP) * (LOGO_W + 3) / (SWEEP_END - SWEEP))) for f in range(SWEEP, SWEEP_END + 1)))
    s.append("txt_end:\t.byte\t" + ", ".join(map(str, ENDS)))
    s.append("\t.balign\t2")
    s.append("txt_cols:")
    for i in range(0, len(COLS), 12):
        s.append("\t.word\t" + ", ".join(f"0x{v:04x}" for v in COLS[i:i + 12]))
    return "\n".join(s) + "\n"


# --- previews ----------------------------------------------------------------------------------------------------

ON, OFF = (236, 240, 255), (14, 16, 22)      # a white OLED-ish look; the real screen colour may differ


def _pil():
    try:
        from PIL import Image  # noqa: F401
        return True
    except ImportError:
        return False


def render(img, scale=4, grid=True):
    from PIL import Image, ImageDraw
    pad = 4 * scale
    im = Image.new("RGB", (W * scale + 2 * pad, H * scale + 2 * pad), (40, 42, 48))
    d = ImageDraw.Draw(im)
    d.rectangle([pad, pad, pad + W * scale - 1, pad + H * scale - 1], fill=OFF)
    g = 1 if grid and scale >= 3 else 0
    for r in range(H):
        for x in range(W):
            if img[r][x]:
                x0, y0 = pad + x * scale, pad + r * scale
                d.rectangle([x0, y0, x0 + scale - 1 - g, y0 + scale - 1 - g], fill=ON)
    return im


def write_outputs(out: pathlib.Path) -> list[pathlib.Path]:
    out.mkdir(parents=True, exist_ok=True)
    fr = frames()
    written = []
    blob = b"".join(to_os_buffer(img) for img in fr)
    (out / "boot_logo_frames.bin").write_bytes(blob)
    (out / "boot_logo_final.bin").write_bytes(to_os_buffer(fr[-1]))
    (out / "boot_logo_data.inc").write_text(asm_include(), encoding="utf-8", newline="\n")
    (out / "boot_logo_final.txt").write_text(
        "\n".join("".join("#" if p else "." for p in row) for row in fr[-1]) + "\n", encoding="utf-8", newline="\n")
    written += [out / n for n in ("boot_logo_frames.bin", "boot_logo_final.bin", "boot_logo_data.inc",
                                  "boot_logo_final.txt")]
    if _pil():
        render(fr[-1], scale=6).save(out / "boot_logo_final.png")
        render(fr[-1], scale=1, grid=False).crop((4, 4, 4 + W, 4 + H)).save(out / "boot_logo_1x.png")
        imgs = [render(img, scale=4) for img in fr]
        hold = [render(fr[-1], scale=4)] * 10          # the stock 10-tick ending (200 ms), then loop
        imgs[0].save(out / "boot_logo.gif", save_all=True, append_images=imgs[1:] + hold, duration=20, loop=0,
                     optimize=False, disposal=1)
        from PIL import Image, ImageDraw
        picks = (0, 6, 12, 20, 30, 35, 44, 54, 79)
        tiles = [render(fr[i], scale=2) for i in picks]
        tw, th = tiles[0].size
        sheet = Image.new("RGB", (3 * tw, 3 * (th + 14)), (40, 42, 48))
        d = ImageDraw.Draw(sheet)
        for n, (i, t) in enumerate(zip(picks, tiles)):
            x, y = (n % 3) * tw, (n // 3) * (th + 14)
            sheet.paste(t, (x, y + 14))
            d.text((x + 8, y + 2), f"frame {i}  ({i * 20} ms)", fill=(200, 200, 210))
        sheet.save(out / "boot_logo_storyboard.png")
        written += [out / "boot_logo_final.png", out / "boot_logo_1x.png", out / "boot_logo.gif",
                    out / "boot_logo_storyboard.png"]
    else:
        print("Pillow not installed: skipped the PNG and GIF previews (pip install pillow)")
    return written


def self_test():
    fr = frames()
    assert len(COLS) <= W, f"text is {len(COLS)} px wide"
    assert TY0 + TROWS <= H, "text runs off the bottom"
    assert LOGO_TOP + LOGO_H <= TY0, "logo overlaps the text"
    for img in fr:
        assert from_os_buffer(to_os_buffer(img)) == img
    # the bitmap convention: top-left pixel seen on screen = OS (0, 63) = bit 0 of byte 7
    probe = [[0] * W for _ in range(H)]
    probe[0][0] = 1
    b = to_os_buffer(probe)
    assert b[7] == 0x01 and sum(b) == 1
    assert fr[0] == [[0] * W for _ in range(H)], "frame 0 must be blank"
    assert all(bar_height(k, NF - 1) == h for k, h in enumerate(HEIGHTS))
    return True


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=pathlib.Path, default=OUT)
    ap.add_argument("--check", action="store_true", help="fail if the committed .bin / .inc differ from the model")
    args = ap.parse_args(argv)
    self_test()
    if args.check:
        ok = True
        want = {"boot_logo_frames.bin": b"".join(to_os_buffer(i) for i in frames()),
                "boot_logo_data.inc": asm_include().encode()}
        for name, data in want.items():
            p = args.out / name
            same = p.exists() and p.read_bytes() == data
            ok &= same
            print(f"{name}: {'up to date' if same else 'OUT OF DATE, run python branding/gen_boot_logo.py'}")
        return 0 if ok else 1
    for p in write_outputs(args.out):
        print(f"wrote {p.relative_to(HERE.parent)}  sha256 {hashlib.sha256(p.read_bytes()).hexdigest()[:12]}")
    print(f"text {len(COLS)} x {TROWS} px at ({TX0}, {TY0}); logo {LOGO_W} x {LOGO_H} at ({LX}, {LOGO_TOP}); "
          f"{NF} frames x 20 ms + 10 ticks = {(NF * 2 + 10) * 10} ms")
    return 0


if __name__ == "__main__":
    sys.exit(main())
