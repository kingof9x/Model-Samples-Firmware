"""Run the m68k hello world in unicorn and check what it wrote.

Usage: python run_hello.py hello.bin
Loads the raw binary at 0x10000, runs from there until the ILLEGAL opcode at the end of
_start, then checks the string written at 0x80000 and the value in d0 against the same
arithmetic done in Python.
"""
import sys

from unicorn import Uc, UcError, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
from unicorn import m68k_const as mk

BASE, BUF, RAM = 0x10000, 0x80000, 0x100000
MSG = b"hello, modded-samples"


def main(path):
    code = open(path, "rb").read()
    uc = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    uc.ctl_set_cpu_model(mk.UC_CPU_M68K_CFV4E)  # ColdFire V4e, the closest unicorn model
    uc.mem_map(0, RAM)
    uc.mem_write(BASE, code)
    stop = code.find(b"\x4a\xfc")  # the ILLEGAL in _start, which comes first
    try:
        uc.emu_start(BASE, BASE + stop, count=200000)
    except UcError as e:
        print("emulator error:", e)
        return 1
    out = bytes(uc.mem_read(BUF, len(MSG) + 1))
    d0 = uc.reg_read(mk.UC_M68K_REG_D0) & 0xFFFFFFFF
    want = (sum(c * (i + 1) for i, c in enumerate(MSG)) + (1000000007 * 9 // 3)) & 0xFFFFFFFF
    print("buffer: %r | d0 = 0x%08x, expected 0x%08x" % (out[:-1].decode(), d0, want))
    if out != MSG + b"\0" or d0 != want:
        print("FAIL")
        return 1
    print("PASS: m68k-elf-gcc code ran on an emulated ColdFire")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
