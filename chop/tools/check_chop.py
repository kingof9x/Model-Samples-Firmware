"""Checks the Chop renders for clicks, dropouts and the engine's promises.

    python3 -I tools/check_chop.py build/renders      (run from the chop/ folder)

For every render it reads the WAV, the .segs hit log and the .info facts, then checks:

  clicks     at every hit start and every gate end, the rendered audio's second
             difference (a sharp-edge detector) must not exceed what the source audio
             itself has at the matching read positions. A cut from one waveform into
             another without a crossfade shows up as a large edge the source never had.
  dropouts   an "ideal" render is rebuilt from the hit log with hard cuts (what should
             be sounding, sample by sample). In every 5 ms block where the ideal is
             audible, the render must not be more than 12 dB quieter.
  straight   with Chop off at the loop's own tempo the render equals the loop, bit for bit.
  repeat     the second pass of the pattern is chopped the same as the first.
  commit     Commit's steps, played with Chop off, give the same audio (checked by the
             renderer, reported in .info).
  live       outside the held regions, a render with Live Chop presses equals the
             render without them (Live Chop saves nothing).
  control    control-hardcuts (1-sample fades) must FAIL the click check, proving the
             check can see clicks.

Standard library only.
"""
import math
import pathlib
import struct
import sys
import wave

HERE = pathlib.Path(__file__).resolve().parent.parent  # chop/
EDGE_MARGIN = 200        # second-difference allowance on top of the source's own edges
BLOCK = 240              # 5 ms
AUDIBLE = 32768 * 10 ** (-45 / 20)
DROP_DB = 12


def load(path):
    with wave.open(str(path)) as w:
        assert w.getframerate() == 48000, f"{path}: not 48 kHz"
        assert w.getnchannels() == 1 and w.getsampwidth() == 2, f"{path}: not 16-bit mono"
        n = w.getnframes()
        return struct.unpack(f"<{n}h", w.readframes(n))


def read_info(path):
    info, multi = {}, {}
    for line in path.read_text().splitlines():
        k, _, v = line.partition("=")
        multi.setdefault(k, []).append(v)
        info[k] = v
    return info, multi


def read_segs(path):
    segs = []
    for line in path.read_text().split("\n"):
        if line.strip():
            t, src, d, ln, layer = line.split()
            segs.append((int(t), int(src), int(d), int(ln), int(layer)))
    segs.sort()
    return segs


def ramp_allowance(get, a, b):
    """Extra edge a 1 ms (48-sample) linear gain ramp may add: 2*dg*dx + x*dg."""
    m = 0
    for i in range(a, b):
        v = 2 * abs(get(i) - get(i - 1)) + abs(get(i))
        if v > m:
            m = v
    return m / 48


def edge_peak(get, a, b):
    """max |x[i] - 2x[i-1] + x[i-2]| for i in [a, b), get(i) returns the sample."""
    m = 0
    for i in range(a, b):
        v = abs(get(i) - 2 * get(i - 1) + get(i - 2))
        if v > m:
            m = v
    return m


def check_one(wav, failures):
    name = wav.stem
    info, multi = read_info(wav.with_suffix(".info"))
    wins = []
    for v in multi.get("live", []):
        press, resume = (int(x) for x in v.split()[:2])
        wins.append((press, resume or 10 ** 9))
    allsegs = read_segs(wav.with_suffix(".segs"))
    # a hit is heard when its layer is the one playing: Live Chop inside the held windows
    def heard(sg):
        inside = any(a <= sg[0] < b for a, b in wins)
        return sg[4] == (1 if inside else 0)
    segs = [sg[:4] for sg in allsegs if heard(sg)]
    every = [sg[:4] for sg in allsegs]
    out = load(wav)
    src = load(HERE / info["break"])
    frames = len(src)
    xf = int(info["xfade"])
    step = int(info["step_q8"]) / 256
    n = len(out)
    control = name.startswith("control-")
    notes = []

    def fail(msg):
        failures.append(f"{name}: {msg}")
        notes.append("FAIL " + msg)

    def rget(i):
        return out[i] if 0 <= i < n else 0

    def sget(seg, i):
        """Source sample the hit `seg` reads at render time i (0 outside the hit)."""
        t, s0, d, ln = seg
        if i < t or i >= t + ln + xf:
            return 0
        return src[(s0 + d * (i - t)) % frames]

    # ---- engine stats and level
    if int(info["hard_steals"]):
        fail(f"{info['hard_steals']} voices stolen while audible")
    peak = max(abs(x) for x in out) if out else 0
    clipped = sum(1 for x in out if x >= 32767 or x <= -32768)
    if clipped:
        fail(f"{clipped} clipped samples")
    if peak < 0.05 * 32768:
        fail("nearly silent")

    # ---- clicks: hit starts and gate ends
    clicks = []
    for seg in every:
        t, s0, d, ln = seg
        if t > 2:
            a, b = t - 2, t + xf + 4
            live = [s for s in every if s != seg and s[0] < b and s[0] + s[3] + xf > a]
            r = edge_peak(rget, a, b)
            e = edge_peak(lambda i: sget(seg, i), a, b) + ramp_allowance(lambda i: sget(seg, i), a, b)
            e += sum(edge_peak(lambda i, s=s: sget(s, i), a, b) +
                     ramp_allowance(lambda i, s=s: sget(s, i), a, b) for s in live)
            if r > e + EDGE_MARGIN:
                clicks.append((t, r, e))
        end = t + ln + xf // 2  # the fade ends here
        if end < n - 4 and not any(abs(s[0] - (t + ln - xf // 2)) <= xf for s in every):
            a, b = end - xf - 2, end + 4
            r = edge_peak(rget, a, b)
            g = lambda i: sget(seg, i) if i < end else 0
            e = edge_peak(g, a, b) + ramp_allowance(g, a, b)
            e += sum(edge_peak(lambda i, s=s: sget(s, i), a, b) +
                     ramp_allowance(lambda i, s=s: sget(s, i), a, b) for s in every
                     if s != seg and s[0] < b and s[0] + s[3] + xf > a)
            if r > e + EDGE_MARGIN:
                clicks.append((end, r, e))
    if control:
        if len(clicks) < 10:
            fail(f"negative control: only {len(clicks)} clicks found in hard cuts, the click check is blind")
        else:
            notes.append(f"control OK: hard cuts give {len(clicks)} clicks")
    elif clicks:
        t, r, e = clicks[0]
        fail(f"{len(clicks)} clicks, first at {t / 48000:.3f}s (edge {r} vs source {e})")

    # ---- dropouts against the ideal (hard-cut) render. Only samples where a hit is
    # meant to be sounding count, minus the 1 ms fades at its edges.
    def layer_ideal(layer):
        ideal, mask = [0] * n, bytearray(n)
        mine = [sg[:4] for sg in allsegs if sg[4] == layer]
        for t, s0, d, ln in mine:
            for k in range(max(0, ln)):
                i = t + k
                if i >= n:
                    break
                ideal[i] = src[(s0 + d * k) % frames]
                mask[i] = 1 if xf <= k < ln - xf else mask[i]
        for t, s0, d, ln in mine:
            for i in range(max(0, t - xf), min(n, t + xf)):
                mask[i] = 0
        return ideal, mask

    ideal, mask = layer_ideal(0)
    if wins:
        li, lm = layer_ideal(1)
        for a_, b_ in wins:
            for i in range(a_, min(b_, n)):
                ideal[i], mask[i] = li[i], lm[i]
            for edge in (a_, b_):
                for i in range(max(0, edge - xf), min(n, edge + 2 * xf)):
                    mask[i] = 0
    drops, gaps = 0, 0
    for a in range(0, n - BLOCK, BLOCK):
        idx = [i for i in range(a, a + BLOCK) if mask[i]]
        if len(idx) < BLOCK // 2:
            if not any(ideal[a:a + BLOCK]):
                gaps += 1
            continue
        ir = math.sqrt(sum(ideal[i] * ideal[i] for i in idx) / len(idx))
        rr = math.sqrt(sum(out[i] * out[i] for i in idx) / len(idx))
        if ir >= AUDIBLE and rr < ir * 10 ** (-DROP_DB / 20):
            drops += 1
            if drops == 1:
                notes.append(f"first dropout block at {a / 48000:.3f}s: render {rr:.0f} vs ideal {ir:.0f}")
    if drops and not control:
        fail(f"{drops} dropout blocks (5 ms) quieter than the hits playing there")

    # ---- straight playback equals the loop
    if info["amount"] == "0" and not multi.get("live") and info["native"] == "1":
        diff = sum(1 for i in range(xf, n) if out[i] != src[i % frames])
        if diff:
            fail(f"Chop off differs from the loop in {diff} samples")
        else:
            notes.append("Chop off = loop, bit exact")

    # ---- repeatability: second pass equals the first
    plen = int(info["pattern_len"])
    passes = int(info["bars"]) * 16 // plen
    if not multi.get("live") and passes >= 2 and not control:
        P = plen * int(info["step_q8"]) / 256
        if info["native"] == "1" and P == int(P):
            P, lead = int(P), int(2 * step)
            diff = sum(1 for i in range(lead, P) if out[i] != out[i + P])
            if diff:
                fail(f"pass 2 differs from pass 1 in {diff} samples")
            else:
                notes.append("pass 2 = pass 1, bit exact")
        else:
            one = [(s, d, ln) for t, s, d, ln in segs if 2 * step <= t < P - step]
            two = [(s, d, ln) for t, s, d, ln in segs if 2 * step + P <= t < 2 * P - step]
            same = len(one) == len(two) and all(
                a[0] == b[0] and a[1] == b[1] and abs(a[2] - b[2]) <= 2 for a, b in zip(one, two))
            if not same:
                fail("pass 2 hits differ from pass 1")
            else:
                notes.append("pass 2 = pass 1 (same hits)")

    # ---- commit
    if "commit_equal" in info:
        if info["commit_equal"] != "1":
            fail("committed steps play differently from the chop")
        else:
            notes.append("commit = chop, bit exact")

    # ---- live chop leaves the pattern alone
    if multi.get("live"):
        ref = load(wav.with_name(name + "-nolive.wav"))
        allowed = [(a, b + xf) for a, b in wins]
        diff = 0
        for i in range(min(n, len(ref))):
            if out[i] != ref[i] and not any(a <= i < b for a, b in allowed):
                diff += 1
        idle = [v.split()[2] for (a, b), v in zip(wins, multi["live"])
                if all(out[i] == ref[i] for i in range(a, min(b, n, len(ref))))]
        if idle:
            fail(f"Live Chop moves changed nothing while held: {', '.join(idle)}")
        if diff:
            fail(f"outside the held regions the render differs from no-Live-Chop in {diff} samples")
        else:
            notes.append(f"{len(allowed)} Live Chop holds, pattern untouched outside them")

    return dict(name=name, hits=len(every), clicks=len(clicks), drops=drops,
                gap_ms=gaps * 5, peak=20 * math.log10(max(peak, 1) / 32768), notes=notes)


def main(folder):
    wavs = sorted(p for p in pathlib.Path(folder).glob("*.wav") if not p.stem.endswith("-nolive"))
    assert wavs, "no renders found"
    failures = []
    print(f"{'render':34} {'hits':>5} {'clicks':>6} {'drops':>5} {'gaps':>7} {'peak':>7}")
    for w in wavs:
        r = check_one(w, failures)
        print(f"{r['name']:34} {r['hits']:5} {r['clicks']:6} {r['drops']:5} "
              f"{r['gap_ms']:5}ms {r['peak']:6.1f}dB")
        for note in r["notes"]:
            print(f"    {note}")
    print()
    print("gaps = 5 ms blocks where nothing is meant to sound (half-time, gated slices).")
    if failures:
        print("\nFAILED:")
        for f in failures:
            print("  " + f)
        sys.exit(1)
    print("All checks passed.")


if __name__ == "__main__":
    main(sys.argv[1])
