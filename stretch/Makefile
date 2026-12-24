# PC build of the stretch engine, harness and tests. `make test` runs the unit tests.
CC ?= gcc
CFLAGS ?= -std=c99 -D_POSIX_C_SOURCE=199309L -O2 -Wall -Wextra
SRC = src/stretch.c src/fname_tempo.c

all: build/stretch_render build/test_fname

build/stretch_render: tools/stretch_render.c tools/wavio.h $(SRC) src/stretch.h src/fname_tempo.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/stretch_render.c $(SRC) -lm

build/test_fname: tests/test_fname.c src/fname_tempo.c src/fname_tempo.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_fname.c src/fname_tempo.c

# Cross-compile for the Model:Samples CPU, to check it builds without an FPU or libc.
coldfire: $(SRC)
	m68k-linux-gnu-gcc -mcpu=54415 -O2 -std=c99 -ffreestanding -Wall -Wextra -c src/stretch.c -o build/stretch.cf.o
	m68k-linux-gnu-gcc -mcpu=54415 -O2 -std=c99 -ffreestanding -Wall -Wextra -c src/fname_tempo.c -o build/fname_tempo.cf.o
	m68k-linux-gnu-size build/stretch.cf.o build/fname_tempo.cf.o

test: build/test_fname
	./build/test_fname

# Random settings (short samples, wide searches, low pitch) under the sanitizers.
build/fuzz_stretch: tests/fuzz_stretch.c src/stretch.c src/stretch.h
	@mkdir -p build
	$(CC) -std=c99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -o $@ tests/fuzz_stretch.c src/stretch.c

fuzz: build/fuzz_stretch
	./build/fuzz_stretch

clean:
	rm -rf build out

.PHONY: all test fuzz clean coldfire
