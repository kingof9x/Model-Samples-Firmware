# Build the ColdFire hello world with the m68k-elf toolchain and run it in unicorn.
# Flags are elekloader's Model:Samples profile (devices/model_cycles.py, shared by model_samples).
CROSS  ?= m68k-elf-
OUT    ?= /tmp/hello-build
CFLAGS := -mcpu=54418 -std=gnu17 -O2 -ffreestanding -fno-builtin -nostdlib -fno-pic -fno-pie \
          -fomit-frame-pointer -Wall -Werror

all: $(OUT)/hello.bin
	python3 run_hello.py $(OUT)/hello.bin

$(OUT)/hello.bin: hello.c start.S hello.ld
	mkdir -p $(OUT)
	$(CROSS)gcc $(CFLAGS) -c hello.c -o $(OUT)/hello.o
	$(CROSS)gcc -mcpu=54418 -c start.S -o $(OUT)/start.o
	$(CROSS)ld -T hello.ld $(OUT)/start.o $(OUT)/hello.o \
	    $$($(CROSS)gcc -mcpu=54418 -print-libgcc-file-name) -o $(OUT)/hello.elf
	$(CROSS)objcopy -O binary $(OUT)/hello.elf $@
	$(CROSS)objdump -d $(OUT)/hello.elf | sed -n '1,14p'

.PHONY: all
