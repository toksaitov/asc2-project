# The comparison of the helpers of the dot-product unit with asc.h: a host
# program, dot.c, built with target/alm/dot_helper.c and the stand-ins of
# this folder for the headers of QEMU that the helpers include, so that it
# needs no build of QEMU. `make` builds it and runs it.
#
# SPDX-License-Identifier: GPL-2.0-or-later

FOLDER_VARIABLES=ALM BUILD
include ../../../folders.mk

CC=gcc
CFLAGS=-g -O2 -std=c11 -I. -I../../../asc2-emulated

BUILD=../../build/dot
ALM=../../target/alm

# The rows of the array, as target/alm/cpu.h has them.
ROWS=$(shell sed -n 's/^\#define ALM_DOT_ROWS \([0-9]*\).*/\1/p' $(ALM)/cpu.h)

.PHONY: all
all: $(BUILD)/dot
	$(BUILD)/dot

# The helpers are compiled from a copy, so that their #include "cpu.h"
# finds the stand-in here and not the cpu.h beside them.
$(BUILD)/dot_helper.c: $(ALM)/dot_helper.c
	mkdir -p $(BUILD)
	cp $(ALM)/dot_helper.c $@

$(BUILD)/dot: dot.c $(BUILD)/dot_helper.c cpu.h qemu/osdep.h exec/helper-proto.h \
              $(ALM)/helper-dot.h.inc $(ALM)/cpu.h ../../../asc2-emulated/asc.h
	$(CC) $(CFLAGS) -DALM_DOT_ROWS=$(ROWS) -o $@ dot.c $(BUILD)/dot_helper.c

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
