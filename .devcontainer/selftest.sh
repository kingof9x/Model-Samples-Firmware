#!/usr/bin/env bash
# modded-samples-selftest: checks that the dev container's toolchain works. Needs no firmware and
# no device; never flashes anything. With the stock file in /firmware it also checks its hash.
#
#   modded-samples-selftest            everything below
#   modded-samples-selftest --quick    versions + the m68k hello world only
#
# Exit code 0 when every check passed (skips are listed, not counted as failures).

set -u
QUICK=0
[ "${1:-}" = "--quick" ] && QUICK=1

PASS=() FAIL=() SKIP=()
WORK=$(mktemp -d /tmp/selftest.XXXXXX)
REFS=/opt/refs
# Model:Samples OS 1.13, as elekloader's devices/model_samples.py knows it.
MS_SYX_SHA256=e11859b68deb7e5e3fe86ab32581212093849c4be5d3950add011eac398a2ce8

step() {  # step "name" command...  : run, show the tail of its output, record the result
    local name=$1; shift
    printf '\n=== %s\n' "$name"
    if "$@" > "$WORK/out.log" 2>&1; then
        tail -n 6 "$WORK/out.log"; PASS+=("$name")
    else
        tail -n 25 "$WORK/out.log"; FAIL+=("$name")
    fi
}

printf '=== Versions\n'
for t in m68k-elf-gcc m68k-elf-as m68k-linux-gnu-as m68k-linux-gnu-gcc python3 node npm git gh rg make; do
    if command -v "$t" >/dev/null; then printf '%-20s %s\n' "$t" "$("$t" --version 2>&1 | head -n1)"
    else printf '%-20s MISSING\n' "$t"; FAIL+=("tool $t"); fi
done
python3 -c 'import unicorn, numpy; print("unicorn", unicorn.__version__, "| numpy", numpy.__version__)' \
    || FAIL+=("python unicorn/numpy")
python3 -c 'import elekloader; print("elekloader", elekloader.__version__)' || FAIL+=("python elekloader")
[ -f "$REFS/LOCK" ] && { echo "pinned references:"; sed 's/^/  /' "$REFS/LOCK"; }

cp -r /opt/modded-samples/hello "$WORK/hello"
step "m68k-elf hello world, run on an emulated ColdFire V4e" make -C "$WORK/hello" OUT="$WORK/hello/build"
step "m68k-linux-gnu binutils assemble ColdFire code" bash -c \
    "printf 'mov3q.l #1,%%d0\nrts\n' | m68k-linux-gnu-as -mcpu=54418 -o '$WORK/t.o' - && m68k-linux-gnu-objdump -d '$WORK/t.o' | tail -n 3"

if [ $QUICK = 0 ]; then
    # elekloader's own firmware-free suites, as its CI runs them (tests.yml), plus the SDK host run.
    # They run on a copy so the pinned reference stays clean.
    cp -r "$REFS/elekloader" "$WORK/elekloader"
    step "elekloader unit tests (test_units.py)" bash -c "cd '$WORK/elekloader' && python3 tests/test_units.py"
    step "elekloader linker refusals (test_link_refusals.py)" bash -c "cd '$WORK/elekloader' && python3 tests/test_link_refusals.py"
    step "elekloader SDK host tests (test_sdk_alpha_host.py)" bash -c "cd '$WORK/elekloader' && python3 tests/test_sdk_alpha_host.py"
    step "elekloader TypeScript engine (node --test)" bash -c "cd '$WORK/elekloader' && node --test js/test/*.test.ts"

    # drumkilla's elektron-model-tweaks: the patcher runs and knows the Model:Samples tweaks.
    step "drumkilla model-tweaks: tweak.py --list" bash -c \
        "cd '$REFS/elektron-model-tweaks' && python3 tweak.py --version && python3 tweak.py --list | grep -A8 'Model:Samples'"

    # Modded Cycles' firmware-free checks (DEVELOPMENT.md): the ACID/arp source we port from.
    cp -r "$REFS/Modded-Cycles" "$WORK/mc"
    step "Modded Cycles: overlap check" bash -c "cd '$WORK/mc' && python3 tools/check_overlaps.py"
    step "Modded Cycles: registry check" bash -c "cd '$WORK/mc' && python3 tools/registry.py --check"
fi

# The stock OS file, if you've put it in the firmware folder (mounted read-only).
FW=/firmware
if [ -d "$FW" ] && ls "$FW"/*.syx >/dev/null 2>&1; then
    for f in "$FW"/*.syx; do
        h=$(sha256sum "$f" | cut -d' ' -f1)
        if [ "$h" = "$MS_SYX_SHA256" ]; then echo "firmware: $(basename "$f") is the stock Model:Samples OS 1.13 (hash matches)"; PASS+=("stock file hash")
        else echo "firmware: $(basename "$f") sha256 $h (not the Model:Samples OS 1.13 file)"; fi
    done
else
    SKIP+=("stock file hash (no .syx in /firmware)")
fi

rm -rf "$WORK"
printf '\n=== Summary\n'
for p in "${PASS[@]}"; do echo "PASS  $p"; done
for s in "${SKIP[@]}"; do echo "SKIP  $s"; done
for f in "${FAIL[@]}"; do echo "FAIL  $f"; done
[ ${#FAIL[@]} -eq 0 ]
