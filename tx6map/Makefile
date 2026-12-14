# TX-6 map: tests and the recording replay tool. Needs a C compiler and make (Windows: WSL2 Ubuntu).
CC ?= cc
CFLAGS ?= -std=c99 -O2 -Wall -Wextra -Werror
BUILD := build

.PHONY: all test replay clean
all: test replay

$(BUILD)/test_tx6: tests/test_tx6.c src/tx6_map.c src/tx6_map.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ tests/test_tx6.c src/tx6_map.c

$(BUILD)/tx6_replay: harness/tx6_replay.c src/tx6_map.c src/tx6_map.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ harness/tx6_replay.c src/tx6_map.c

test: $(BUILD)/test_tx6
	$(BUILD)/test_tx6

replay: $(BUILD)/tx6_replay
	$(BUILD)/tx6_replay tests/sample-recording.csv

clean:
	rm -rf $(BUILD)
