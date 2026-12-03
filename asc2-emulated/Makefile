CC=gcc
CFLAGS=-g -std=c11
LDLIBS=-lncurses

# The amount of RAM in bytes, when it is not the 192 KB of `asc.h`:
# `make -B RAM_SIZE=0x800000` builds a machine with 8 MB
ifdef RAM_SIZE
CFLAGS+=-DRAM_SIZE=$(RAM_SIZE)
endif

.PHONY: all
all: asc

asc: asc.c asc.h
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

.PHONY: clean
clean:
	rm -rf asc asc.dSYM
