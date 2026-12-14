# Arp: tests and PC renders. Needs a C compiler and make (on Windows: WSL2 Ubuntu, `sudo apt install build-essential`).
CC ?= cc
CFLAGS ?= -std=c99 -O2 -Wall -Wextra -Werror
BUILD := build
SCRIPTS := $(wildcard scripts/*.txt)
WAVS := $(patsubst scripts/%.txt,$(BUILD)/renders/%.wav,$(SCRIPTS))

.PHONY: all test render clean
all: test render

$(BUILD)/test_arp: tests/test_arp.c tests/mc_reference.c src/arp_core.c src/arp_core.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ tests/test_arp.c tests/mc_reference.c src/arp_core.c

$(BUILD)/arp_sim: harness/arp_sim.c src/arp_core.c src/arp_core.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ harness/arp_sim.c src/arp_core.c -lm

test: $(BUILD)/test_arp
	$(BUILD)/test_arp

$(BUILD)/renders/%.wav: scripts/%.txt $(BUILD)/arp_sim
	@mkdir -p $(BUILD)/renders
	$(BUILD)/arp_sim $< -o $@ > $(BUILD)/renders/$*.txt
	@cat $(BUILD)/renders/$*.txt | head -12

render: $(WAVS)

clean:
	rm -rf $(BUILD)
