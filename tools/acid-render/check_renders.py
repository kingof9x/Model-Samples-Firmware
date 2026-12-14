"""Sanity checks on the ACID renders: right sample format, audible, not clipped, and the
05 pattern's C2 lands at the right pitch. Standard library only."""
import math
import pathlib
import struct
import sys
import wave

def load(path):
    with wave.open(str(path)) as w:
        assert w.getframerate() == 48000, f"{path}: not 48 kHz"
        assert w.getnchannels() == 1 and w.getsampwidth() == 2, f"{path}: not 16-bit mono"
        n = w.getnframes()
        return struct.unpack(f"<{n}h", w.readframes(n))

def pitch(seg):
    best = max(range(300, 1200), key=lambda lag: sum(seg[i] * seg[i + lag] for i in range(0, 2500, 2)))
    return 48000 / best

def main(folder):
    wavs = sorted(pathlib.Path(folder).glob("*.wav"))
    assert wavs, "no renders found"
    for p in wavs:
        d = load(p)
        peak = max(abs(x) for x in d) / 32768
        assert peak < 0.999, f"{p.name}: clipped"
        assert peak > 0.05, f"{p.name}: nearly silent (peak {peak:.3f})"
        print(f"{p.name}: peak {20 * math.log10(peak):.1f} dBFS")
    c2 = pitch(load(pathlib.Path(folder) / "05-knob-sweep-cutoff.wav")[200:4200])
    assert abs(c2 - 65.41) < 1.0, f"C2 rendered at {c2:.2f} Hz"
    print(f"C2 pitch: {c2:.2f} Hz (expected 65.41)")

if __name__ == "__main__":
    main(sys.argv[1])
