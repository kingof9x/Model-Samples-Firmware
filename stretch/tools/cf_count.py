#!/usr/bin/env python3
"""Count ColdFire instructions per frame for one stretch setting.

usage: cf_count.py RAW_S16LE ALGO TEMPO_X10 LEN16 [FRAMES] [-DNAME=VALUE ...]
Prints JSON: {"ipf": instructions per frame, "peak": most in one 32-frame block}.
Needs m68k-linux-gnu-gcc and qemu-m68k (apt: gcc-m68k-linux-gnu qemu-user).
"""
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    raw, algo, tempo, len16 = sys.argv[1:5]
    rest = sys.argv[5:]
    frames = 24000
    if rest and not rest[0].startswith("-"):
        frames = int(rest.pop(0))
    with tempfile.TemporaryDirectory() as d:
        exe = os.path.join(d, "bench")
        subprocess.check_call(
            ["m68k-linux-gnu-gcc", "-mcpu=54415", "-O2", "-std=gnu99", "-ffreestanding", "-nostdlib",
             "-static", f'-DRAW="{os.path.abspath(raw)}"', f"-DALGO={algo}", f"-DTEMPO_X10={tempo}",
             f"-DLEN16={len16}", f"-DFRAMES={frames}", *rest, "-o", exe,
             os.path.join(HERE, "cf_bench.c")])
        p = subprocess.Popen(["qemu-m68k", "-cpu", "cfv4e", "-one-insn-per-tb", "-d", "exec,nochain",
                              "-D", "/dev/stdout", exe], stdout=subprocess.PIPE, text=True)
        blocks, cur, started, in_mark = [], 0, False, False
        for line in p.stdout:
            if not line.startswith("Trace"):
                continue
            mark = line.rstrip().endswith("blk_mark")
            if mark and not in_mark:
                if started:
                    blocks.append(cur)
                started, cur = True, 0
            in_mark = mark
            if started and not mark:
                cur += 1
        p.wait()
        if p.returncode:
            sys.exit(f"qemu exited with {p.returncode}")
    total = sum(blocks)
    print(json.dumps({"ipf": round(total / frames, 1), "peak": max(blocks), "blocks": len(blocks)}))


if __name__ == "__main__":
    main()
