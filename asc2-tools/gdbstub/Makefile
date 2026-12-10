FOLDER_VARIABLES=BUILD_DIR
include ../../folders.mk

CC = gcc
CFLAGS = -g -std=c11
ASA = ../../asc2-assembler/asa
REFTRACE = ../reftrace/asc_reftrace
BUILD_DIR = build
RAM_SIZE_8M = 0x800000

ifeq ($(OS),Windows_NT)
LDLIBS=-lws2_32
endif

.PHONY: all check clean

all: asc_gdb asc_gdb_8m

asc_gdb: asc_gdb.c rsp.h transport.h ../../asc2-emulated/program_dir.h ../reftrace/trace_common.h ../../asc2-emulated/asc.h ../../asc2-emulated/firmware_elf.h
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

asc_gdb_8m: asc_gdb.c rsp.h transport.h ../../asc2-emulated/program_dir.h ../reftrace/trace_common.h ../../asc2-emulated/asc.h ../../asc2-emulated/firmware_elf.h
	$(CC) $(CFLAGS) -O2 -DRAM_SIZE=$(RAM_SIZE_8M) \
	    -DPROGRAM_NAME='"asc_gdb_8m"' -o $@ $< $(LDLIBS)

$(ASA):
	$(MAKE) -C ../../asc2-assembler all

$(REFTRACE):
	$(MAKE) -C ../reftrace asc_reftrace

check: all $(ASA) $(REFTRACE)
	@mkdir -p $(BUILD_DIR)/tmp
	sh check.sh

clean:
	rm -rf asc_gdb asc_gdb_8m asc_gdb.dSYM asc_gdb_8m.dSYM "$(BUILD_DIR)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
