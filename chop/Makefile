# Chop and Live Chop: PC harness. Needs a C compiler, make and Python 3 (stdlib only).
CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror -std=c99 -pedantic
BUILD := build
TOOL := $(BUILD)/chop_render
ENGINE := $(wildcard engine/*.c) $(wildcard engine/*.h)
SCENARIOS := $(wildcard scenarios/*.txt)
WAVS := $(patsubst scenarios/%.txt,$(BUILD)/renders/%.wav,$(SCENARIOS))
CONTROL := scenarios/02-jungle-amen-174.txt

.PHONY: all render check clean m68k

all: $(TOOL)

$(TOOL): tools/chop_render.c $(ENGINE)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -Iengine engine/*.c tools/chop_render.c -o $@

$(BUILD)/renders/%.wav: scenarios/%.txt $(TOOL)
	@mkdir -p $(BUILD)/renders
	$(TOOL) $< $(BUILD)/renders

# Negative control for the click check: a scenario rendered with 1-sample "fades".
# The checker must find clicks in it, or the check itself is broken.
$(BUILD)/renders/control-hardcuts.wav: $(CONTROL) $(TOOL)
	@mkdir -p $(BUILD)/control
	$(TOOL) $(CONTROL) $(BUILD)/control --hard-cuts
	cp $(BUILD)/control/$(basename $(notdir $(CONTROL)))-hardcuts.wav $@
	cp $(BUILD)/control/$(basename $(notdir $(CONTROL)))-hardcuts.segs $(BUILD)/renders/control-hardcuts.segs
	cp $(BUILD)/control/$(basename $(notdir $(CONTROL)))-hardcuts.info $(BUILD)/renders/control-hardcuts.info

render: $(WAVS) $(BUILD)/renders/control-hardcuts.wav

check: render
	python3 -I tools/check_chop.py $(BUILD)/renders

# The engine must build for a 68k CPU with no FPU and pull in no float helpers.
# (LLVM has no ColdFire CPU; 68020 + soft-float shows the same thing: integer only.)
NM ?= $(shell command -v llvm-nm || command -v llvm-nm-18 || echo nm)

m68k:
	@mkdir -p $(BUILD)/m68k
	for f in engine/*.c; do clang --target=m68k-unknown-linux-gnu -mcpu=68020 -msoft-float -O2 -std=c99 -Wall -Werror -ffreestanding -c $$f -o $(BUILD)/m68k/$$(basename $$f .c).o || exit 1; done
	@if $(NM) -u $(BUILD)/m68k/*.o | grep -E '__(add|sub|mul|div|fix|float|extend|trunc|cmp|eq|ne|lt|le|gt|ge|un)[sdtx]f'; then echo "float helpers found"; exit 1; fi
	@echo "engine builds for m68k, no float helpers. External symbols:"; $(NM) -u $(BUILD)/m68k/*.o | grep -v ':$$' | sort -u

clean:
	rm -rf build
