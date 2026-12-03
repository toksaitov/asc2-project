# Builds the programs of Linux on ASC2 and the list of the files of its first
# file system.
#
# The programs use nolibc, the small C library that the kernel keeps in its
# own tree, `tools/include/nolibc`, with our `arch-alm.h`. Each one is
# compiled by clang, linked by `ld.lld` with `flat.ld` and with the
# relocations kept, and turned into a flat file by alm-elf2flt.

# The kernel's tree, unpacked and patched by `make -C .. tree`, and the
# directory of clang and `ld.lld`: the same two as in `../Makefile`

FOLDER_VARIABLES=BUILD_DIR HOST_DIR LINUX_SRC LLVM SYSROOT
include ../../folders.mk

VERSION=6.18.65
LINUX_SRC=$(abspath ../build/linux-$(VERSION))
LLVM=$(abspath ../../asc2-llvm/build/bin)

CC=$(LLVM)/clang
HOST_CC=gcc
ELF2FLT=../tools/elf2flt/alm-elf2flt
BUILD_DIR=build

# The headers of nolibc and of the kernel. nolibc's `headers_standalone`
# would build the kernel's headers inside its tree, and Kbuild then refuses
# every build in another directory (`O=`), so the kernel's headers are built
# in `build/headers` and installed beside nolibc's.
SYSROOT=$(BUILD_DIR)/sysroot

CFLAGS=--target=alm -Os -std=gnu11 -Wall -ffreestanding -fno-asynchronous-unwind-tables -fno-ident -nostdinc -I $(SYSROOT)/include
LDFLAGS=-static -Wl,--emit-relocs -Wl,-T,flat.ld

# The stack of a program, in bytes. A stack does not grow without an MMU.
STACK_SIZE=8192

PROGRAMS=init sh hello sleep badaddr restart
FLAT_FILES=$(PROGRAMS:%=$(BUILD_DIR)/%)

.PHONY: all
all: $(FLAT_FILES) $(BUILD_DIR)/initramfs.list

# `../Makefile` knows when the tree is out of date: a file of `../linux` or a
# patch that is newer, new or deleted. The marker file is newer after it only
# when the tree has changed.
$(LINUX_SRC)/.copied: FORCE
	$(MAKE) -C .. tree

.PHONY: FORCE
FORCE:

$(SYSROOT)/.installed: $(LINUX_SRC)/.copied
	mkdir -p $(BUILD_DIR)
	$(MAKE) -C $(LINUX_SRC)/tools/include/nolibc ARCH=alm OUTPUT=$(abspath $(BUILD_DIR))/ headers
	$(MAKE) -C $(LINUX_SRC) ARCH=alm HOSTCC=$(HOST_CC) O=$(abspath $(BUILD_DIR))/headers \
	  INSTALL_HDR_PATH=$(abspath $(SYSROOT)) headers_install
	touch $@

$(ELF2FLT): ../tools/elf2flt/alm-elf2flt.c ../linux/arch/alm/include/asm/flat.h
	$(MAKE) -C ../tools/elf2flt all

$(FLAT_FILES:%=%.elf): $(BUILD_DIR)/%.elf: %.c flat.ld $(SYSROOT)/.installed
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<

$(FLAT_FILES): $(BUILD_DIR)/%: $(BUILD_DIR)/%.elf $(ELF2FLT)
	$(ELF2FLT) -s $(STACK_SIZE) $< $@

# The list for the kernel's gen_init_cpio, with the directory of the
# programs in the place of @BIN@. The kernel is built with the path of this
# file as its CONFIG_INITRAMFS_SOURCE.
$(BUILD_DIR)/initramfs.list: initramfs.list
	mkdir -p $(BUILD_DIR)
	sed 's|@BIN@|$(abspath $(BUILD_DIR))|' initramfs.list > $@

# The check needs no compiler for Alm. It builds the same programs for this
# computer, which must run Linux, with the same nolibc, types the lines of
# `test/session.in` into the shell, and compares what the shell and its
# programs print with `test/session.expect`. Then it packs the list of the
# file system with the kernel's gen_init_cpio and compares the names in the
# archive with `test/initramfs.expect`.
HOST_DIR=$(BUILD_DIR)/host
HOST_PROGRAMS=$(PROGRAMS:%=$(HOST_DIR)/%)
HOST_CFLAGS=-Os -std=gnu11 -Wall -fno-asynchronous-unwind-tables -fno-ident -nostdlib -static -I $(LINUX_SRC)/tools/include/nolibc

$(HOST_PROGRAMS): $(HOST_DIR)/%: %.c $(LINUX_SRC)/.copied
	mkdir -p $(HOST_DIR)
	$(HOST_CC) $(HOST_CFLAGS) -o $@ $< -lgcc

$(HOST_DIR)/gen_init_cpio: $(LINUX_SRC)/.copied
	mkdir -p $(HOST_DIR)
	$(HOST_CC) -O2 -o $@ $(LINUX_SRC)/usr/gen_init_cpio.c

.PHONY: check
check: $(HOST_PROGRAMS) $(HOST_DIR)/gen_init_cpio
	@rm -rf "$(HOST_DIR)/dir"
	@mkdir -p $(HOST_DIR)/dir/sub
	@echo "a file of one line" > $(HOST_DIR)/dir/sub/file
	@cd $(HOST_DIR) && ./sh < ../../test/session.in > session.out 2>&1; \
	status=$$?; \
	if [ $$status -ne 0 ] || ! cmp -s ../../test/session.expect session.out; then \
		diff ../../test/session.expect session.out; \
		echo "FAILED: session (status $$status, the output differs from test/session.expect)"; \
		exit 1; \
	fi
	@echo "passed: session ($$(grep -c '' test/session.in) lines typed, $$(grep -c '' test/session.expect) lines printed)"
	@sed 's|@BIN@|$(abspath $(HOST_DIR))|' initramfs.list > $(HOST_DIR)/initramfs.list
	@$(HOST_DIR)/gen_init_cpio $(HOST_DIR)/initramfs.list > $(HOST_DIR)/initramfs.cpio || { echo "FAILED: initramfs (gen_init_cpio refused the list)"; exit 1; }
	@cpio -t --quiet < $(HOST_DIR)/initramfs.cpio > $(HOST_DIR)/initramfs.out; \
	if ! cmp -s test/initramfs.expect $(HOST_DIR)/initramfs.out; then \
		diff test/initramfs.expect $(HOST_DIR)/initramfs.out; \
		echo "FAILED: initramfs (the names in the archive differ from test/initramfs.expect)"; \
		exit 1; \
	fi
	@echo "passed: initramfs ($$(grep -c '' test/initramfs.expect) names in the archive)"

.PHONY: clean
clean:
	rm -rf "$(BUILD_DIR)"

# A removal above puts HOST_DIR before a "/": an empty one would make it a path from
# the root, and a space would split it, so each must be one word with no space around it
ifneq ($(words $(HOST_DIR)),1)
$(error HOST_DIR is empty or has a space, which a removal would turn into a path from the root or split: nothing was done)
endif
ifneq "$(HOST_DIR)" "$(strip $(HOST_DIR))"
$(error HOST_DIR has a space around it, which a removal would split: nothing was done)
endif

# The removals above put BUILD_DIR before a "/" (through HOST_DIR): an empty one would make
# them paths from the root, and a space would split them, so it must be one word
# with no space around it
ifneq ($(words $(BUILD_DIR)),1)
$(error BUILD_DIR is empty or has a space, which a removal would turn into a path from the root or split: nothing was done)
endif
ifneq "$(BUILD_DIR)" "$(strip $(BUILD_DIR))"
$(error BUILD_DIR has a space around it, which a removal would split: nothing was done)
endif

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
