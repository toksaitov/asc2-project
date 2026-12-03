# Under the GNU General Public License, version 3 or later, as GDB is.
# See COPYING3 for the license.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Checks the disassembler and the relocations of GDB for Alm. `make check`
# checks that the instruction table matches asc.h, compares `x/i` of GDB with
# `llvm-objdump -d` over the ELFs of the C suite and over the programs of
# `asc2-tests/asm`, each assembled by clang and linked by ld.lld, then
# reads a symbol and a line of an unlinked `-g` object through its
# relocations, and compares the words that BFD relocates with those that
# ld.lld writes. The ELFs of the C suite, named by C_TESTS of
# `asc2-tests/Makefile`, are made by `make -C asc2-tests c-suite`.

HERE:=$(abspath $(dir $(lastword $(MAKEFILE_LIST))))
FOLDER_VARIABLES=GDB_OBJ GDB_SRC HERE LLVM_BIN OUT PROJECT TESTS
include $(HERE)/../../../folders.mk

PROJECT=$(abspath $(HERE)/../../..)
LLVM_BIN=$(PROJECT)/asc2-llvm/build/bin
GDB=$(PROJECT)/asc2-gdb/build/bin/alm-elf-gdb
TESTS=$(PROJECT)/asc2-tests
OUT=$(PROJECT)/asc2-gdb/build/test/disasm

# The folders the next line uses, checked before it runs a make there (the
# check above leaves a value with a "$" to the end)
$(foreach v,HERE PROJECT TESTS,$(call FOLDER_CHECK,$(v)))

# The C suite's own list of its tests, read from its Makefile, so that an
# ELF missing from a half-built folder fails the check.
C_TESTS:=$(shell $(MAKE) -s --no-print-directory -C $(TESTS) print-c-tests)
C_ELFS=$(patsubst %,$(TESTS)/build/c/%.elf,$(C_TESTS))
ASM_ELFS=$(patsubst $(TESTS)/asm/%.s,$(OUT)/asm/%.elf,$(wildcard $(TESTS)/asm/*.s))

.PHONY: check
check: opc c asm reloc

.PHONY: opc
opc:
	python3 $(HERE)/../../tools/gen-opc.py --check

.PHONY: c
c:
	@test -n "$(C_TESTS)" || { echo "Failed to read C_TESTS of asc2-tests/Makefile"; exit 1; }
	@for elf in $(C_ELFS); do \
	    test -f $$elf || { echo "Failed to find $$elf; run 'make -C asc2-tests c-suite'"; exit 1; }; \
	done
	python3 $(HERE)/compare.py $(GDB) $(LLVM_BIN) c $(C_ELFS)

.PHONY: asm
asm: $(ASM_ELFS)
	python3 $(HERE)/compare.py $(GDB) $(LLVM_BIN) asm $(ASM_ELFS)

# The programs keep `main` local, and the entry is never used here, so the
# link gives it as 0. ld.lld places `.text` at its usual address.
$(OUT)/asm/%.o: $(TESTS)/asm/%.s
	@mkdir -p $(dir $@)
	$(LLVM_BIN)/clang --target=alm -c -o $@ $<

$(OUT)/asm/%.elf: $(OUT)/asm/%.o
	$(LLVM_BIN)/ld.lld -e 0 -o $@ $<

.PHONY: reloc
reloc: $(OUT)/reloc.o $(OUT)/words.o $(OUT)/errors.o $(OUT)/relocate
	sh $(HERE)/reloc.sh $(GDB) $(LLVM_BIN) $(HERE)/reloc.c $(OUT)/reloc.o
	sh $(HERE)/words.sh $(OUT)/relocate $(LLVM_BIN) $(OUT)/words.o $(OUT)/errors.o

# reloc.sh counts the addresses of the functions from one `.text`, so the
# functions do not get a section each.
$(OUT)/reloc.o: $(HERE)/reloc.c
	@mkdir -p $(dir $@)
	$(LLVM_BIN)/clang --target=alm -O0 -g -fno-function-sections -c -o $@ $<

$(OUT)/words.o $(OUT)/errors.o: $(OUT)/%.o: $(HERE)/%.s
	@mkdir -p $(dir $@)
	$(LLVM_BIN)/clang --target=alm -c -o $@ $<

# `relocate` is linked with libbfd of the GDB build, and with the libraries
# that the build linked libbfd with.
GDB_VERSION:=$(shell sed -n 's/^VERSION=//p' $(PROJECT)/asc2-gdb/Makefile)
GDB_OBJ=$(PROJECT)/asc2-gdb/build/obj
GDB_SRC=$(PROJECT)/asc2-gdb/build/gdb-$(GDB_VERSION)
BFD_LIBS=$(GDB_OBJ)/bfd/.libs/libbfd.a \
         $(GDB_OBJ)/libsframe/.libs/libsframe.a \
         $(GDB_OBJ)/libiberty/libiberty.a \
         -L$(GDB_OBJ)/zlib -lz \
         $(shell sed -n 's/^ZSTD_LIBS = //p' $(GDB_OBJ)/bfd/Makefile 2> /dev/null)

$(OUT)/relocate: $(HERE)/relocate.c $(GDB_OBJ)/bfd/.libs/libbfd.a
	@mkdir -p $(dir $@)
	$(CC) -O2 -I$(GDB_OBJ)/bfd -I$(GDB_SRC)/include -o $@ $< $(BFD_LIBS)

.PHONY: clean
clean:
	rm -rf "$(OUT)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
