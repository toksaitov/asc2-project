FOLDER_VARIABLES=BUILD_DIR FSTEST_C_DIR FSTEST_DIR TCC_DIR USER_DIR
include ../folders.mk

ASA=../asc2-assembler/asa
TCC_DIR=../asc2-tcc
TCC=$(TCC_DIR)/build/tcc
LIBTCC1=$(TCC_DIR)/build/libtcc1.a
BUILD_DIR=build

# The converter and the runner for the machine with 8 MB of RAM, which the
# kernel is tested on
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw_8m
REFTRACE=../asc2-tools/reftrace/asc_reftrace_8m

# The addresses of a firmware image: the code in the boot ROM, the variables in RAM
KERNEL_LDFLAGS=-nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000

# The layout of a program: TinyCC's linker places it at 0x00400000 by itself.
# The second puts the code at 0, below USERBASE, for a program that exec
# must refuse.
PROGRAM_LDFLAGS=-nostdlib
LOW_LDFLAGS=-nostdlib -Wl,-Ttext=0x0

# The compiler for Alm, the library that every link ends with, and the
# files that the output depends on: each C file is compiled again when one
# of them changes, and so the kernel and every program are linked again.
ALM_CC=$(TCC)
ALM_LIB=$(LIBTCC1)
ALM_TOOLS=$(TCC) $(LIBTCC1)

# `make TOOLCHAIN=gcc` builds xv6 into build/gcc with alm-elf-gcc of
# ../asc2-gcc at -O2, and links it with libgcc through `ld.lld` and the
# layouts of ../asc2-llvm/test/link, which are the layouts of TinyCC's
# linker. The last option keeps an access through a pointer that GCC proves
# null an access, so the fault reaches the kernel as it does under TinyCC.
# The assembly files go through asa under either compiler.
TOOLCHAIN=tcc
ifeq ($(TOOLCHAIN),gcc)
GCC=../asc2-gcc/build/install/bin/alm-elf-gcc
LINK_DIR=../asc2-llvm/test/link
BUILD_DIR=build/gcc
ALM_CC=$(GCC) -O2 -ffreestanding -fno-isolate-erroneous-paths-dereference
ALM_LIB=$(shell $(GCC) -print-libgcc-file-name)
KERNEL_LDFLAGS=-nostdlib -Wl,-T,$(LINK_DIR)/firmware.ld
PROGRAM_LDFLAGS=-nostdlib -Wl,-T,$(LINK_DIR)/program.ld
LOW_LDFLAGS=-nostdlib -Wl,--image-base=0x0 -Wl,-Ttext=0x0
ALM_TOOLS=$(GCC) $(shell $(GCC) -print-prog-name=cc1) ../asc2-llvm/build/bin/ld.lld $(ALM_LIB) $(LINK_DIR)/firmware.ld $(LINK_DIR)/program.ld
endif

# entry.o goes first: the chip starts at the first instruction of the image
OBJS = \
	entry.o\
	alm.o\
	bio.o\
	bridge.o\
	console.o\
	exec.o\
	file.o\
	fs.o\
	ide.o\
	idesum.o\
	initcode.o\
	kalloc.o\
	log.o\
	main.o\
	picirq.o\
	pipe.o\
	proc.o\
	sleeplock.o\
	spinlock.o\
	string.o\
	swtch.o\
	syscall.o\
	sysfile.o\
	sysproc.o\
	timer.o\
	trapasm.o\
	trap.o\
	vm.o\

HEADERS=$(wildcard *.h)

.PHONY: all
all: tools $(BUILD_DIR)/bridge.checked $(BUILD_DIR)/xv6.bin $(BUILD_DIR)/fs.img

# The assembler, the compiler with its library, the converters and the
# runners, which `fs-tools` of `fs.mk` makes. The files made with a tool
# name it as a prerequisite, as `fs.mk` says.
.PHONY: tools
tools: fs-tools

# The disk. `fs.mk` makes `$(BUILD_DIR)/fs.img` from the files of `FS_FILES`:
# the README of xv6 and the programs, which `user/user.mk` adds to the list.
FS_FILES=README
-include user/user.mk
include fs.mk

# `bridge.h` repeats numbers of `asc.h`. The two are compiled together, and
# the compiler refuses a name that has two values.
$(BUILD_DIR)/bridge.checked: bridge.h ../asc2-emulated/asc.h
	@mkdir -p $(BUILD_DIR)
	sed -n '/^#define RP_/p' bridge.h | $(CC) -std=c11 -fsyntax-only -Werror -x c -include ../asc2-emulated/asc.h -
	@touch $@

# A link names the object files of its prerequisites, without the compiler
# and its library.
$(BUILD_DIR)/%.o: %.c $(HEADERS) $(ALM_TOOLS)
	@mkdir -p $(dir $@)
	$(ALM_CC) -Wall -I . -c -o $@ $<

$(BUILD_DIR)/%.o: %.s $(ASA)
	@mkdir -p $(dir $@)
	$(ASA) -c $< $@

$(BUILD_DIR)/xv6.elf: $(addprefix $(BUILD_DIR)/,$(OBJS)) $(ALM_TOOLS)
	$(ALM_CC) $(KERNEL_LDFLAGS) -o $@ $(filter %.o,$^) $(ALM_LIB)

# The firmware image that the emulator and the bridge load
$(BUILD_DIR)/%.bin: $(BUILD_DIR)/%.elf $(ELF2FW)
	$(ELF2FW) $< $@

# The proof of the kernel with no disk: the kernel with probe/fs.c in
# place of the file system and the disk, and the program probe/probe.c as
# its "init". The run types the bytes of probe/probe.in, and the console
# must show the lines of probe/probe.expect; the address of the instruction
# that faults is left out of the comparison, since it moves with every
# change of the compiler.
PROBE_OBJS=$(filter-out bio.o fs.o ide.o idesum.o log.o,$(OBJS)) probe/fs.o probe/image.o
PROBE_MAX_RETIRED=50000000

$(BUILD_DIR)/probe/init: $(BUILD_DIR)/probe/user.o $(BUILD_DIR)/probe/probe.o $(ALM_TOOLS)
	$(ALM_CC) $(PROGRAM_LDFLAGS) -o $@ $(filter %.o,$^) $(ALM_LIB)

# asa opens the file of `.incbin` from the directory where it runs. It runs
# in the directory of the probe, so that image.s takes the `init` of this
# build and of no other.
$(BUILD_DIR)/probe/image.o: probe/image.s $(BUILD_DIR)/probe/init $(ASA)
	cd $(dir $@) && $(abspath $(ASA)) -c $(abspath $<) $(notdir $@)

$(BUILD_DIR)/probe.elf: $(addprefix $(BUILD_DIR)/,$(PROBE_OBJS)) $(ALM_TOOLS)
	$(ALM_CC) $(KERNEL_LDFLAGS) -o $@ $(filter %.o,$^) $(ALM_LIB)

# The runner stops at the last byte of the probe's last line, before its
# new line. `-r` fills the RAM with ones first, as a real machine may have it.
.PHONY: probe
probe: tools $(BUILD_DIR)/bridge.checked $(BUILD_DIR)/probe.bin
	@$(REFTRACE) -q -r -c -u "probe: done" -n $(PROBE_MAX_RETIRED) -i probe/probe.in -o $(BUILD_DIR)/probe.out $(BUILD_DIR)/probe.bin \
	  > $(BUILD_DIR)/probe.count 2> $(BUILD_DIR)/probe.log; \
	status=$$?; \
	{ sed 's/ ip 0x[0-9a-f]*/ ip 0x?/' $(BUILD_DIR)/probe.out; echo; } > $(BUILD_DIR)/probe.lines; \
	if [ $$status -ne 0 ] || ! cmp -s probe/probe.expect $(BUILD_DIR)/probe.lines; then \
		cat $(BUILD_DIR)/probe.log $(BUILD_DIR)/probe.lines; \
		echo "FAILED: xv6/probe (status $$status)"; \
		exit 1; \
	fi; \
	cat $(BUILD_DIR)/probe.lines; \
	echo "passed: xv6/probe ($$(cat $(BUILD_DIR)/probe.count))"

# How much of the boot ROM and of the RAM the kernel takes. The image
# starts with the sizes of the variables that have a starting value and of
# the instructions. The ELF file has two program headers after its header of
# 52 bytes, and the word at 20 of the second one, at 104 in the file, is
# the size of all variables in memory.
.PHONY: size
size: tools $(BUILD_DIR)/xv6.bin
	@od -A n -t u4 -j 8 -N 4 $(BUILD_DIR)/xv6.bin | awk '{ print "instructions: " $$1 " bytes of the 262144 of the boot ROM" }'
	@od -A n -t u4 -j 4 -N 4 $(BUILD_DIR)/xv6.bin | awk '{ print "variables with a starting value: " $$1 " bytes" }'
	@od -A n -t u4 -j 104 -N 4 $(BUILD_DIR)/xv6.elf | awk '{ print "all variables: " $$1 " bytes of RAM" }'

# Keeps the object files, which `make` would remove as intermediate files
.SECONDARY:

.PHONY: clean
clean:
	rm -rf "$(BUILD_DIR)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
