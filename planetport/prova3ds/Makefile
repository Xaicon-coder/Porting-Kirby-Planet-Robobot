# Programma di prova per 3DS: serve devkitARM con libctru e citro3d (https://devkitpro.org).
ifeq ($(strip $(DEVKITARM)),)
$(error Imposta DEVKITARM, per esempio /opt/devkitpro/devkitARM)
endif
PREFISSO := $(DEVKITARM)/bin/arm-none-eabi-
STRUMENTI := $(DEVKITPRO)/tools/bin
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := -O2 -Wall -Werror -mword-relocations -ffunction-sections $(ARCH) -D__3DS__ -I$(DEVKITPRO)/libctru/include -Ibuild

build/prova3ds.3dsx: build/prova3ds.elf
	$(STRUMENTI)/3dsxtool $< $@

build/prova3ds.elf: build/main.o build/shader.o
	$(PREFISSO)gcc -specs=3dsx.specs $(ARCH) $^ -L$(DEVKITPRO)/libctru/lib -lcitro3d -lctru -lm -o $@

build/main.o: source/main.c build/shader.h
	$(PREFISSO)gcc $(CFLAGS) -c $< -o $@

build/shader.h: source/shader.v.pica
	mkdir -p build
	$(STRUMENTI)/picasso -o build/shader.shbin $<
	$(STRUMENTI)/bin2s -a 4 -H build/shader.h build/shader.shbin > build/shader.s
	$(PREFISSO)gcc $(ARCH) -c build/shader.s -o build/shader.o

clean:
	rm -rf build
.PHONY: clean
