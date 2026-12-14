CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c99
BUILD := build
RENDER := $(BUILD)/acid_render
PATTERNS := $(wildcard patterns/acid/*.txt)
WAVS := $(patsubst patterns/acid/%.txt,$(BUILD)/renders/%.wav,$(PATTERNS))

.PHONY: all render clean

all: $(RENDER)

$(RENDER): tools/acid-render/acid_render.c engines/acid/acid_dsp.h engines/acid/acid_tables.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -Iengines/acid $< -o $@ -lm

$(BUILD)/renders/%.wav: patterns/acid/%.txt $(RENDER)
	@mkdir -p $(BUILD)/renders
	$(RENDER) $< $@

render: $(WAVS)

clean:
	rm -rf $(BUILD)
