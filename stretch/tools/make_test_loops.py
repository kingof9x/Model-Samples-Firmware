#!/usr/bin/env python3
"""Synthesize the two built-in test loops (numpy only, CC0):

  chord_120bpm_2bar.wav   sustained just-intonation A chord (110/137.5/165 Hz,
                          all harmonics of 27.5 Hz) so splice artifacts show up
                          as energy between the harmonics
  clicks_120bpm_1bar.wav  16th-note clicks with accents on the beat, for exact
                          onset-timing checks

usage: make_test_loops.py OUTDIR
"""
import os
import sys
import wave

import numpy as np

SR = 48000


def write(path, x):
    x = np.clip(np.round(x * 32767), -32768, 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(x.tobytes())


def frames(bpm, bars):
    return int(round(bars * 4 * 60 / bpm * SR))


def chord():
    n = frames(120, 2)
    t = np.arange(n) / SR
    x = np.zeros(n)
    for f0 in (110.0, 137.5, 165.0):
        # Band-limited saw, harmonics up to 6 kHz, 1/k rolloff with a gentle tilt.
        for k in range(1, int(6000 / f0) + 1):
            x += np.sin(2 * np.pi * f0 * k * t) / k * np.exp(-k / 18)
    # A slow swell that returns to its start so the loop seam is clean.
    env = 0.75 + 0.25 * np.cos(2 * np.pi * t / (n / SR))
    x *= env
    return 0.89 * x / np.max(np.abs(x))


def clicks():
    n = frames(120, 1)
    x = np.zeros(n)
    step = n // 16
    rng = np.random.default_rng(7)
    for i in range(16):
        amp = 1.0 if i % 4 == 0 else 0.45
        L = 1200
        burst = rng.standard_normal(L) * np.exp(-np.arange(L) / 150)
        burst += np.sin(2 * np.pi * 1800 * np.arange(L) / SR) * np.exp(-np.arange(L) / 300)
        x[i * step:i * step + L] += amp * burst
    return 0.89 * x / np.max(np.abs(x))


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out, exist_ok=True)
    write(os.path.join(out, "chord_120bpm_2bar.wav"), chord())
    write(os.path.join(out, "clicks_120bpm_1bar.wav"), clicks())


if __name__ == "__main__":
    main()
