CC=gcc
CFLAGS=-g -std=c11
LDLIBS=-lncurses
RAM_SIZE_8M=0x800000

# The amount of RAM in bytes, when it is not the 192 KB of `asc.h`:
# `make -B RAM_SIZE=0x400000` builds a machine with 4 MB
ifdef RAM_SIZE
asc: CFLAGS+=-DRAM_SIZE=$(RAM_SIZE)
endif

.PHONY: all
all: asc

asc: asc.c asc.h firmware_elf.h program_dir.h host_disk.h console.h
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

# The machine with 8 MB of RAM, which Linux needs, under a name of its own
asc_8m: asc.c asc.h firmware_elf.h program_dir.h host_disk.h console.h
	$(CC) $(CFLAGS) -DRAM_SIZE=$(RAM_SIZE_8M) -DPROGRAM_NAME='"asc_8m"' -o $@ $< $(LDLIBS)

.PHONY: clean
clean:
	rm -rf asc asc.dSYM asc_8m asc_8m.dSYM
