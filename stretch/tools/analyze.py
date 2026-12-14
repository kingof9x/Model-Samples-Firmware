#!/usr/bin/env python3
"""Measure stretch renders and write a Markdown report (numpy only).

usage: analyze.py RESULTS.jsonl SRC_DIR RENDER_DIR CPU.jsonl REPORT.md

For every render line written by stretch_render it measures:
  lock      largest distance between a trig (or the end) and where the
            sequencer says it falls, tempo ramps included (frames)
  seam      the step at each re-trig against the steepest steps already in
            the source (99.9th percentile of |diff|), dB; at or below the
            source's own loop point means the re-trig adds no click
  onsets    each source onset, moved to where it should land at the new
            tempo, matched to detected output onsets within 35 ms:
            mean timing error, share found, and extra onsets per loop
            (doubled or smeared transients)
  colour    long-term 1/3-octave spectrum against the source (dB RMS);
            pitch-preserving stretch should stay near 0
  extra     onsets found in the output that no source onset explains
  inharm    chord loop only: energy between the harmonics of 27.5 Hz (dB
            below total); splices that don't line up raise it
"""
import json
import os
import sys
import wave

import numpy as np

SR = 48000


def read(path):
    with wave.open(path, "rb") as w:
        n, ch, sw = w.getnframes(), w.getnchannels(), w.getsampwidth()
        b = w.readframes(n)
    assert sw == 2
    x = np.frombuffer(b, "<i2").astype(np.float64) / 32768
    if ch > 1:
        x = x.reshape(-1, ch).mean(axis=1)
    return x


def stft_mag(x, n=1024, hop=256):
    if len(x) < n:
        x = np.pad(x, (0, n - len(x)))
    win = np.hanning(n)
    frames = 1 + (len(x) - n) // hop
    idx = np.arange(n)[None, :] + hop * np.arange(frames)[:, None]
    return np.abs(np.fft.rfft(x[idx] * win, axis=1)), hop


def onsets(x):
    m, hop = stft_mag(x)
    m = np.log1p(100 * m)
    flux = np.maximum(m[1:] - m[:-1], 0).sum(axis=1)
    flux = np.concatenate([[0], flux])
    if flux.max() <= 0:
        return np.array([], dtype=int)
    k = 8
    pad = np.pad(flux, k, mode="edge")
    local = np.array([pad[i:i + 2 * k + 1].mean() for i in range(len(flux))])
    thr = local + 0.08 * flux.max()
    peaks = []
    min_gap = int(0.05 * SR / hop)
    for i in range(1, len(flux) - 1):
        if flux[i] > thr[i] and flux[i] >= flux[i - 1] and flux[i] >= flux[i + 1]:
            if peaks and i - peaks[-1] < min_gap:
                if flux[i] > flux[peaks[-1]]:
                    peaks[-1] = i
                continue
            peaks.append(i)
    return np.array(peaks, dtype=int) * hop


def third_octave(x):
    n = 8192
    if len(x) < n:
        x = np.pad(x, (0, n - len(x)))
    win = np.hanning(n)
    segs = range(0, len(x) - n + 1, n // 2)
    p = np.mean([np.abs(np.fft.rfft(x[s:s + n] * win)) ** 2 for s in segs], axis=0)
    f = np.fft.rfftfreq(n, 1 / SR)
    centres = 1000 * 2.0 ** (np.arange(-14, 11) / 3)   # 63 Hz .. 10 kHz
    out = []
    for c in centres:
        sel = (f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))
        out.append(p[sel].sum() + 1e-20)
    return 10 * np.log10(np.array(out))


def colour(src, y):
    a, b = third_octave(src), third_octave(y)
    d = (b - b.max()) - (a - a.max())
    keep = (a - a.max()) > -50   # ignore bands the source barely has
    return float(np.sqrt(np.mean(d[keep] ** 2)))


def inharm(x):
    n = SR  # 1 Hz bins
    if len(x) < n:
        return None
    win = np.hanning(n)
    segs = range(0, len(x) - n + 1, n // 2)
    p = np.mean([np.abs(np.fft.rfft(x[s:s + n] * win)) ** 2 for s in segs], axis=0)
    f = np.fft.rfftfreq(n, 1 / SR)
    band = (f >= 50) & (f <= 4000)
    near = np.abs(f - 27.5 * np.round(f / 27.5)) <= 3
    tot = p[band].sum()
    off = p[band & ~near].sum()
    return float(10 * np.log10(off / tot + 1e-12))


def seam_db(y, t, ref):
    """Step at a re-trig against the steepest steps in the source (99.9th
    percentile of |diff|). <= 0 dB: no bigger than what the loop already has."""
    if t < 1 or t >= len(y):
        return None
    return float(20 * np.log10(abs(y[t] - y[t - 1]) / ref + 1e-6))


def frame_of(r, p16):
    """Output frame where sequencer position p16 (sixteenths) falls."""
    t0, t1 = r["tempo"], r["tempo_end"]
    if t0 == t1:
        return p16 * 15.0 * SR / t0
    total = r["loops"] * r["len16"]
    k = (t1 - t0) / total
    return 15.0 * SR / k * np.log((t0 + k * p16) / t0)


def analyse(r, src_dir, ren_dir):
    src = read(os.path.join(src_dir, r["in"]))
    y = read(os.path.join(ren_dir, r["out"]))
    out = dict(r)
    L16 = r["len16"]
    trigs = r["trigs"]
    r["loops"] = len(trigs) if not r["free"] else r.get("loops", 2)
    # Lock: every trig and the end where the sequencer says they should be.
    exp_trigs = [frame_of(r, j * L16) for j in range(len(trigs))] + [frame_of(r, len(trigs) * L16)]
    errs = [a - e for a, e in zip(trigs + [r["frames"]], exp_trigs)]
    out["lock_err"] = float(max(errs, key=abs))
    ref = np.percentile(np.abs(np.diff(src)), 99.9) + 1e-9
    seams = [seam_db(y, t, ref) for t in trigs[1:]]
    seams = [v for v in seams if v is not None]
    out["seam_db"] = max(seams) if seams else None
    out["src_seam_db"] = float(20 * np.log10(abs(src[0] - src[-1]) / ref + 1e-6))

    is_chord = r["in"].startswith("chord_")
    if not is_chord:
        so = onsets(src)
        per16 = len(src) / L16
        exp = []
        for j in range(len(trigs)):
            exp += [frame_of(r, j * L16 + o / per16) for o in so]
        exp = np.array([e for e in exp if e < len(y) - 2048])
        det = onsets(y)
        tol = 0.035 * SR
        errs, used = [], set()
        for e in exp:
            if len(det) == 0:
                break
            i = int(np.argmin(np.abs(det - e)))
            if abs(det[i] - e) <= tol:
                errs.append(abs(det[i] - e))
                used.add(i)
        out["onset_found"] = len(errs) / len(exp) if len(exp) else None
        out["onset_err_ms"] = float(np.mean(errs) * 1000 / SR) if errs else None
        out["extra_onsets"] = (len(det) - len(used)) / max(1, len(trigs))
    if r["tempo"] == r["tempo_end"]:
        out["colour_db"] = colour(src, y)
    if is_chord:
        out["inharm_db"] = inharm(y)
        out["inharm_src_db"] = inharm(src)
    return out


def fmt(v, f="{:.1f}"):
    return "–" if v is None else f.format(v)


def label(r):
    a = r["algo"].upper()
    if r["algo"] == "akai":
        a += f" c{r['cyc']}" + (f" xf{r['xfade']}" if r["xfade"] else "")
    elif r["algo"] == "clean" and (r["cyc"], r["search"], r["decim"]) != (512, 256, 8):
        a += f" (hop {r['cyc']}, search {r['search']}, decim {r['decim']})"
    return a


def main():
    res_p, src_dir, ren_dir, cpu_p, rep_p = sys.argv[1:6]
    rows = [json.loads(l) for l in open(res_p) if l.strip()]
    an = [analyse(r, src_dir, ren_dir) for r in rows]
    json.dump(an, open(os.path.splitext(rep_p)[0] + ".json", "w"), indent=1)
    cpu = [json.loads(l) for l in open(cpu_p) if l.strip()] if os.path.exists(cpu_p) else []

    L = []
    L.append("# Stretch harness report\n")
    L.append("Generated by `stretch/run_all.sh`. Each render is 2 passes of the loop with a trig every "
             "Len sixteenths, at the project tempo shown. Columns are explained in "
             "[`tools/analyze.py`](../tools/analyze.py).\n")
    if cpu:
        L.append("## CPU cost on the Model:Samples CPU (instruction counts)\n")
        L.append("ColdFire build (`-mcpu=54415`), every executed instruction counted under "
                 "`qemu-m68k -cpu cfv4e`, setup subtracted. Budget at 250 MHz and 48 kHz is "
                 "5,208 cycles per frame for the whole device. The % column assumes 1.5 cycles per "
                 "instruction (a cautious guess for the V4 core with cache misses on sample reads), "
                 "so treat it as an estimate until it is measured on the unit.\n")
        L.append("| Loop | Algo | Tempo | Instr / frame | Peak instr in one 32-frame block | ≈ % of CPU per track |")
        L.append("|---|---|---|---|---|---|")
        for c in cpu:
            L.append(f"| {c['loop']} | {c['label']} | {c['tempo']} | {c['ipf']} | {c.get('peak', '–')} | "
                     f"{c['ipf'] * 1.5 / 5208 * 100:.2f} % |")
        L.append("")

    by_loop = {}
    for r in an:
        by_loop.setdefault(r["in"], []).append(r)
    for loop, rs in by_loop.items():
        L.append(f"## {loop}\n")
        r0 = rs[0]
        L.append(f"Tag: {r0['src_bpm']} BPM, Len {r0['len16']} sixteenths "
                 f"(from name: bpm {['none','tag','bare','derived','guess'][r0['bpm_from']]}, "
                 f"len {['none','tag','bare','derived','guess'][r0['len_from']]}).\n")
        chord = loop.startswith("chord_")
        L.append(f"Source's own loop point: {fmt(r0['src_seam_db'])} dB on the seam scale.\n")
        hdr = "| Algo | Tempo | Lock (frames) | Seam (dB) |"
        if chord:
            hdr += f" Colour (dB) | Inharmonic (dB, source {fmt(r0.get('inharm_src_db'))}) |"
        else:
            hdr += " Onsets found | Onset error (ms) | Extra onsets / loop | Colour (dB) |"
        L.append(hdr)
        L.append("|" + "---|" * (hdr.count("|") - 1))
        for r in sorted(rs, key=lambda r: (r["tempo"], r["tempo_end"], label(r))):
            tempo = f"{r['tempo']:g}" if r["tempo"] == r["tempo_end"] else f"{r['tempo']:g}→{r['tempo_end']:g}"
            if r["pitch_st"]:
                tempo += f" ({r['pitch_st']:+g} st)"
            line = f"| {label(r)} | {tempo} | {fmt(r.get('lock_err'), '{:+.1f}')} | {fmt(r.get('seam_db'))} |"
            if chord:
                line += f" {fmt(r.get('colour_db'))} | {fmt(r.get('inharm_db'))} |"
            else:
                line += (f" {fmt(r.get('onset_found'), '{:.0%}')} | {fmt(r.get('onset_err_ms'))} | "
                         f"{fmt(r.get('extra_onsets'))} | {fmt(r.get('colour_db'))} |")
            L.append(line)
        L.append("")
    open(rep_p, "w").write("\n".join(L) + "\n")


if __name__ == "__main__":
    main()
