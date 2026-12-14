#!/bin/bash
# Build, test, render the tempo matrix, count ColdFire instructions and write
# the report.
#
#   ./run_all.sh [PACK_LOOPS_DIR] [OUT_DIR]
#
# PACK_LOOPS_DIR: optional folder with loops from the modded-samples test pack
#   (brk01-amenish_165bpm_4bar.wav, brk06-funky_100bpm_4bar.wav,
#    acid03_G_135bpm_4bar.wav); the two synthetic loops are always made.
# OUT_DIR: where renders go (default stretch/out). Needs gcc, python3 + numpy.
# The CPU table also needs m68k-linux-gnu-gcc and qemu-m68k
#   (Ubuntu/WSL: sudo apt install gcc-m68k-linux-gnu qemu-user); skipped if missing.
set -euo pipefail
cd "$(dirname "$0")"
PACK=${1:-}
OUT=${2:-out}
SRC=$OUT/src
REN=$OUT/renders
mkdir -p "$SRC" "$REN" results

make -s
./build/test_fname > "$OUT/test_fname.txt" || { cat "$OUT/test_fname.txt"; exit 1; }
tail -1 "$OUT/test_fname.txt"

python3 tools/make_test_loops.py "$SRC"
if [ -n "$PACK" ]; then
  for f in brk01-amenish_165bpm_4bar.wav brk06-funky_100bpm_4bar.wav acid03_G_135bpm_4bar.wav; do
    [ -f "$PACK/$f" ] && cp "$PACK/$f" "$SRC/"
  done
fi

RES=$OUT/results.jsonl
: > "$RES"
render() {  # loop tempo algo label [extra args]
  local loop=$1 tempo=$2 algo=$3 label=$4; shift 4
  local stem=${loop%.wav}
  local out="${stem}__${label}__${tempo//\//-}.wav"
  ./build/stretch_render "$SRC/$loop" "$REN/$out" --algo "$algo" --tempo "${tempo%%/*}" \
     $( [[ $tempo == */* ]] && echo --tempo-end "${tempo##*/}" ) "$@" >> "$RES"
}

matrix() {  # loop src_tempo tempos...
  local loop=$1 src=$2; shift 2
  [ -f "$SRC/$loop" ] || return 0
  render "$loop" "$src" std std
  for t in "$@"; do
    render "$loop" "$t" akai akai
    render "$loop" "$t" clean clean
  done
}

matrix clicks_120bpm_1bar.wav 120 80 100 140 174
matrix chord_120bpm_2bar.wav 120 80 100 140 174
matrix brk01-amenish_165bpm_4bar.wav 165 120 140 174 190
matrix brk06-funky_100bpm_4bar.wav 100 80 90 120 140
matrix acid03_G_135bpm_4bar.wav 135 100 120 150 174

# Variants: short AKAI cycle and a heavier CLEAN, on the tonal loops.
for spec in "chord_120bpm_2bar.wav 80" "chord_120bpm_2bar.wav 174" "acid03_G_135bpm_4bar.wav 100"; do
  set -- $spec
  [ -f "$SRC/$1" ] || continue
  render "$1" "$2" akai akai-c300 --cyc 300
  render "$1" "$2" akai akai-c1200-xf64 --xfade 64
  render "$1" "$2" clean clean-hq --search 384 --match 512 --decim 4
  render "$1" "$2" clean clean-c2048 --cyc 2048 --search 900
done
# Tempo ramp: the loop must stay locked while the tempo moves (gate for B4).
for algo in akai clean; do
  [ -f "$SRC/brk01-amenish_165bpm_4bar.wav" ] && render brk01-amenish_165bpm_4bar.wav 140/180 $algo $algo-ramp --loops 4
  render clicks_120bpm_1bar.wav 90/150 $algo $algo-ramp --loops 8
done
# Pitch with stretch (fixed length, transposed).
render chord_120bpm_2bar.wav 140 clean clean-pitch-5 --pitch -5
render chord_120bpm_2bar.wav 140 akai akai-pitch-5 --pitch -5

echo "$(wc -l < "$RES") renders in $REN"

# ColdFire instruction counts.
CPU=$OUT/cpu.jsonl
: > "$CPU"
if command -v m68k-linux-gnu-gcc >/dev/null && command -v qemu-m68k >/dev/null; then
  cpu() {  # loop tempo_x10 len16 algo label [defines]
    local loop=$1 t=$2 l=$3 a=$4 label=$5; shift 5
    [ -f "$SRC/$loop" ] || return 0
    python3 - "$SRC/$loop" "$OUT/${loop%.wav}.raw" <<'PY'
import sys, wave
w = wave.open(sys.argv[1]); open(sys.argv[2], "wb").write(w.readframes(w.getnframes()))
PY
    local r
    r=$(python3 tools/cf_count.py "$OUT/${loop%.wav}.raw" "$a" "$t" "$l" 24000 "$@")
    echo "{\"loop\":\"$loop\",\"tempo\":$((t / 10)),\"label\":\"$label\",${r#\{}" >> "$CPU"
  }
  for spec in "brk01-amenish_165bpm_4bar.wav 64 1200 1740" "chord_120bpm_2bar.wav 32 800 1740" "clicks_120bpm_1bar.wav 16 800 1740"; do
    set -- $spec
    for t in $3 $4; do
      cpu "$1" "$t" "$2" 0 "STD (no stretch, pitch path)"
      cpu "$1" "$t" "$2" 1 "AKAI c1200"
      cpu "$1" "$t" "$2" 2 "CLEAN"
      cpu "$1" "$t" "$2" 2 "CLEAN hop 2048, search 900 (pads)" -DCYC=2048 -DSEARCH=900
      cpu "$1" "$t" "$2" 2 "CLEAN-HQ (search 384, decim 4, match 512)" -DSEARCH=384 -DDECIM=4 -DMATCH=512
    done
  done
  cpu chord_120bpm_2bar.wav 1400 32 1 "AKAI c1200, pitch -5 st" -DPITCH_Q16=49097
  cpu chord_120bpm_2bar.wav 1400 32 2 "CLEAN, pitch -5 st" -DPITCH_Q16=49097
  rm -f "$OUT"/*.raw
else
  echo "m68k-linux-gnu-gcc / qemu-m68k not found: skipping the CPU table"
fi

python3 tools/analyze.py "$RES" "$SRC" "$REN" "$CPU" results/report.md
echo "report: stretch/results/report.md"
