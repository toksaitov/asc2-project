FOLDER_VARIABLES=BOARD_8M_DIR BOARD_BUILD_DIR BOARD_KERNEL_DIR BOARD_TANG_DIR \
  CLANG_BUILD_DIR C_BUILD_DIR EMU_BUILD_DIR GCC_BUILD_DIR GCC_DIR \
  KERNEL_BUILD_DIR KERNEL_EXPECT_DIR LLVM_DIR LONG_BUILD_DIR \
  MEASURE_BUILD_DIR RACH2_BUILD_DIR RACH2_DIR TCC_DIR XV6_DIR
include ../folders.mk

CC=gcc
CCFLAGS=-g -std=c11
ASA=../asc2-assembler/asa
# `-r` fills RAM with other bytes than zeros before a program runs: the RAM of
# the real machine keeps its bytes over a reset
REFTRACE=../asc2-tools/reftrace/asc_reftrace
REFTRACE_FLAGS=-q -r
REFTRACE_INC=$(abspath ../asc2-tools/reftrace)
EMU_BUILD_DIR=build/emu

TCC_DIR=../asc2-tcc
TCC=$(TCC_DIR)/build/tcc
LIBTCC1=$(TCC_DIR)/build/libtcc1.a
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
C_BUILD_DIR=build/c

RACH2_DIR=../asc2-rach2
RACH2_BUILD_DIR=$(RACH2_DIR)/build
KERNEL=$(RACH2_BUILD_DIR)/rach2.bin
KRFFS=../asc2-tools/krffs/asc_krffs
KERNEL_BUILD_DIR=build/kernel

# The disk of the kernel's tests: the shell, the utilities, and the programs that check the kernel
KERNEL_DISK=$(RACH2_BUILD_DIR)/tests/disk.img

# The disk of the machine itself: the shell, the utilities, the programs of the showcase, and the welcome
SHOWCASE_DISK=$(RACH2_BUILD_DIR)/system.img

# clang and `ld.lld` of `../asc2-llvm`, which `make` there builds, and its
# runtime library. `make clang-suite` builds the C programs and the kernel
# with them at -O2: at -O0 the programs of the showcase do not fit on its
# disk. A program is linked by clang, which calls `ld.lld`; a firmware image
# takes its layout from the script `firmware.ld`, a program of rach2 from
# `program.ld`, the layout that TinyCC gives it, and loses its symbols, as
# TinyCC's does: `tests/execs.c` reads `args` whole into 4096 bytes.
LLVM_DIR=$(abspath ../asc2-llvm)
CLANG=$(LLVM_DIR)/build/bin/clang --target=alm -O2 -ffreestanding
LLVM_MAJOR=$(shell sed -n 's/^VERSION=\([0-9]*\).*/\1/p' $(LLVM_DIR)/Makefile)
CLANG_RT=$(LLVM_DIR)/build/lib/clang/$(LLVM_MAJOR)/lib/alm/libclang_rt.builtins.a
CLANG_LDFLAGS=-nostdlib -Wl,-T,$(LLVM_DIR)/test/link/firmware.ld
CLANG_PROGRAM_LDFLAGS=-nostdlib -Wl,-T,$(LLVM_DIR)/test/link/program.ld -Wl,--strip-all
# The files that the output of clang and `ld.lld` depends on: rach2 builds its images again when one changes
CLANG_TOOLCHAIN=$(LLVM_DIR)/build/bin/clang $(LLVM_DIR)/build/bin/ld.lld $(CLANG_RT) $(LLVM_DIR)/test/link/firmware.ld $(LLVM_DIR)/test/link/program.ld
CLANG_BUILD_DIR=build/clang

# alm-elf-gcc of `../asc2-gcc`, which `make` there builds with libgcc.
# `make gcc-suite` builds the C programs and the kernel with it at -O2, as
# `clang-suite` does with clang, and with the same linker scripts: the
# driver links through `ld.lld`. The archive of libgcc is named on the
# command line, since `-nostdlib` keeps the driver from adding it. At -O2
# GCC turns an access through a pointer that it proves null into
# `__builtin_trap`, which calls `abort` on a machine with no trap
# instruction; the kernel has no `abort`, and `tests/crash.c` writes through
# NULL on purpose to fault, so the access stays an access.
GCC_DIR=$(abspath ../asc2-gcc)
GCC_DRIVER=$(GCC_DIR)/build/install/bin/alm-elf-gcc
ALM_GCC=$(GCC_DRIVER) -O2 -ffreestanding -fno-isolate-erroneous-paths-dereference
LIBGCC=$(shell $(GCC_DRIVER) -print-libgcc-file-name 2> /dev/null)
# The files that the output of alm-elf-gcc and `ld.lld` depends on
GCC_TOOLCHAIN=$(GCC_DRIVER) $(shell $(GCC_DRIVER) -print-prog-name=cc1 2> /dev/null) $(LLVM_DIR)/build/bin/ld.lld $(LIBGCC) $(LLVM_DIR)/test/link/firmware.ld $(LLVM_DIR)/test/link/program.ld
GCC_BUILD_DIR=build/gcc

# `make SDK=folder` checks the programs of an unpacked SDK in place of the
# tree's own: the suites take the assembler, the emulator, the small tools,
# the three compilers with their libraries and the linker scripts from the
# package and build none of them. Rach2 is built into `build/sdk/rach2`,
# apart from the tree's build, and its make is given the package's tools.
SDK=
ifneq ($(SDK),)
EMU_BUILD_DIR=build/sdk/emu
LONG_BUILD_DIR=build/sdk/long
C_BUILD_DIR=build/sdk/c
KERNEL_BUILD_DIR=build/sdk/kernel
CLANG_BUILD_DIR=build/sdk/clang
GCC_BUILD_DIR=build/sdk/gcc
SDK_DIR=$(abspath $(SDK))
ASA=$(SDK_DIR)/bin/asa
REFTRACE=$(SDK_DIR)/bin/asc_reftrace
TCC=$(SDK_DIR)/bin/alm-tcc
LIBTCC1=$(SDK_DIR)/lib/tcc/libtcc1.a
ELF2FW=$(SDK_DIR)/bin/asc_elf2fw
KRFFS=$(SDK_DIR)/bin/asc_krffs
RACH2_BUILD_DIR=$(abspath build/sdk/rach2)
RACH2_TOOLS=ASA=$(ASA) ELF2FW=$(ELF2FW) KRFFS=$(KRFFS)
CLANG=$(SDK_DIR)/bin/alm-clang -O2 -ffreestanding
CLANG_RT=$(shell $(SDK_DIR)/bin/alm-clang -print-resource-dir)/lib/alm/libclang_rt.builtins.a
CLANG_LDFLAGS=-nostdlib -Wl,-T,$(SDK_DIR)/alm/bare/firmware.ld
CLANG_PROGRAM_LDFLAGS=-nostdlib -Wl,-T,$(SDK_DIR)/alm/rach2/program.ld -Wl,--strip-all
CLANG_TOOLCHAIN=$(SDK_DIR)/bin/alm-clang $(SDK_DIR)/bin/alm-ld.lld $(CLANG_RT) $(SDK_DIR)/alm/bare/firmware.ld $(SDK_DIR)/alm/rach2/program.ld $(SDK_DIR)/VERSION
GCC_DRIVER=$(SDK_DIR)/bin/alm-elf-gcc
GCC_TOOLCHAIN=$(GCC_DRIVER) $(LIBGCC) $(CLANG_TOOLCHAIN) $(shell $(GCC_DRIVER) -print-prog-name=cc1)
endif

# The script that runs a program on the board through the Pico
BRIDGE=python3 -I ../asc2-bridge/host/bridge.py
BOARD_BUILD_DIR=build/board
# The longest time of a session of the kernel on the board, in seconds. The
# board runs about 60000 instructions a second.
BOARD_KERNEL_SECONDS=1500

# `kernel/screen` on the board: the seconds after the start at which the
# bridge presses the button. The first press starts a flight of `burkut`,
# whose first picture waits for it by then; the second, four seconds long,
# ends the game.
BOARD_SCREEN_PRESSES=45 60:4000

# The RAM of the board's build: empty for the 192 KB of the Pico, `8M` for
# the 8 MB build of the Tang Nano 20K. The kernel prints its RAM, so with
# `8M` the kernel checks of `board-suite` take what the console shows from
# the sessions on `asc_reftrace_tang`, the machine of that build, with the
# same kernel and disk. `board-tang` runs them into $(BOARD_TANG_DIR).
BOARD_RAM=
TANG_REFTRACE=../asc2-tools/reftrace/asc_reftrace_tang
BOARD_TANG_DIR=$(BOARD_BUILD_DIR)/tang
ifeq ($(BOARD_RAM),8M)
BOARD_KERNEL=board-tang
BOARD_KERNEL_DIR=$(BOARD_TANG_DIR)
BOARD_SHELL_EXPECT=$(BOARD_TANG_DIR)/shell.out
BOARD_TESTS_EXPECT=$(BOARD_TANG_DIR)/tests.out
BOARD_SCREEN_EXPECT=$(BOARD_TANG_DIR)/screen.out
BOARD_SCREEN_FRAME=$(BOARD_TANG_DIR)/screen.frame
else ifeq ($(BOARD_RAM),)
BOARD_KERNEL=
BOARD_KERNEL_DIR=$(KERNEL_BUILD_DIR)
BOARD_SHELL_EXPECT=kernel/shell.expect
BOARD_TESTS_EXPECT=kernel/tests.expect
BOARD_SCREEN_EXPECT=kernel/screen.expect
BOARD_SCREEN_FRAME=kernel/screen.frame
else
$(error Invalid BOARD_RAM '$(BOARD_RAM)': empty or 8M)
endif

# The 8 MB build of the Tang Nano 20K with its bridge paired, for
# `board-tang-8m` and `board-tang-8m-linux`. Paired, the disk and the blits
# reach all of RAM, as on `asc_reftrace_8m`, whose runs give the lines that
# the board must show. Both targets keep their files in $(BOARD_8M_DIR).
# `board/session.py` runs a session on the board and keeps its console, for
# the sessions that `bridge.py check` cannot compare whole.
REFTRACE_8M=../asc2-tools/reftrace/asc_reftrace_8m
BOARD_8M_DIR=$(BOARD_BUILD_DIR)/8m
BOARD_8M=BOARD_RAM=8M TANG_REFTRACE=$(REFTRACE_8M) BOARD_TANG_DIR=$(BOARD_8M_DIR)
SESSION=python3 -I board/session.py
SHOWCASE_END=Reset it to restart.

# The presses of `kernel/showcase` on the board, as `kernel/showcase.events`
# gives them to the emulator: after the first line of each program that a
# hold ends, the seconds after that line, and a hold of three seconds last.
# `mark` ends by itself.
BOARD_SHOWCASE_PRESSES=1.6 3.2 4.8 6.4 8 9.6 11.6:3000

# Linux on the board: the disks, the kernel without the MMU, the loader, the
# longest session in seconds, and the most instructions of a session on the
# emulator. The first session with the MMU runs about 334 million
# instructions. The kernel's faults and the mask of the lines of
# `linux-mmu/` are those of `linux-mmu/Makefile`, and the mask of `linux/`
# that of `linux/Makefile`.
# The build of linux-mmu's disk moves it from its own work folder into the run's folder
# (BOARD_DISK_OUT), and the sessions and the board take that file: a build of linux-mmu that runs
# meanwhile changes nothing of this run
BOARD_LINUX_MMU_DISK=$(BOARD_8M_DIR)/linux-mmu.img
# the same file for the make in linux-mmu: this folder put before a relative path, by text, so a link in it is
# resolved before the ".." after it, as the steps here resolve it (abspath would drop "<link>/.." and name
# another file)
override BOARD_LINUX_MMU_DISK_HERE=$(if $(filter /%,$(BOARD_LINUX_MMU_DISK)),$(BOARD_LINUX_MMU_DISK),$(CURDIR)/$(BOARD_LINUX_MMU_DISK))
BOARD_LINUX_DISK=$(BOARD_8M_DIR)/linux.img
# The MMU disk's name reaches the make in linux-mmu on its command line, where
# a "$" would be read again as a variable, so neither disk may hold one
$(foreach v,BOARD_LINUX_MMU_DISK BOARD_LINUX_DISK,$(if $(findstring $$,$($(v))),$(error $(v) has the character $$, which the make in linux-mmu would read as a variable: nothing was done)))
BOARD_LINUX_IMAGE=linux/build/kernel/arch/alm/boot/Image
LINUX_LOADER=../asc2-linux/boot/build/loader.bin
BOARD_LINUX_SECONDS=10800
BOARD_LINUX_RETIRED=1000000000
BOARD_LINUX_BAD=Bad page|BUG|Oops|Unable to handle|Kernel panic
BOARD_LINUX_MMU_MASK=sed -e '/^= /b' -e 's/[0-9][0-9]*/N/g' -e 's/  */ /g' \
	-e 's/ [JFMASOND][a-z][a-z] N / M N /'
BOARD_LINUX_MASK=sed 's/^\([A-Za-z_()]*: *\)[0-9][0-9]*\( kB\)*$$/\1N\2/'

# The C program that the board also runs one instruction at a time, and the
# number of its first instructions that are compared with the emulator's
BOARD_STEPS_TEST=types
BOARD_STEPS=40

# The bytes that the Pico sends as a keyboard: a press and a release of the
# key A. `board/keys.events` has the same bytes for the emulator.
BOARD_KEYS=1c f0 1c
BOARD_PRESSES=0.5 1.2

# xv6 and the disk that its `mkfs` makes. xv6 needs the machine with 8 MB of
# RAM, which is the second runner.
XV6_DIR=../asc2-xv6
XV6=$(XV6_DIR)/build/xv6.bin
XV6_DISK=$(XV6_DIR)/build/fs.img
XV6_REFTRACE=../asc2-tools/reftrace/asc_reftrace_8m

# The directory of one run of `xv6-suite`, which the run makes under
# `build/tmp` and removes when it ends; the shell's own variable, so the
# command line cannot set it (an empty one would put the files at the root)
override XV6_RUN_DIR=$$run

# The last words of the `README` of xv6. xv6 has no call that stops the
# machine, so the last line of a session prints them, and the runner ends the
# run there.
XV6_END=run "make qemu".

# A session at the shell of xv6 runs about 50 million instructions, and
# `usertests` about 6.6 billion
XV6_MAX_RETIRED=500000000
XV6_USERTESTS_MAX_RETIRED=10000000000

# A line that `ls` of xv6 prints: a name, the type, the inode, and the size
XV6_LS_LINE='^[^ ][^ ]*  *[123] [0-9][0-9]* [0-9][0-9]*$$'

# The assembly tests: `EMU_TESTS` and `EMU_DOUBLE_FAULT_TESTS`
include asm/tests.mk

# Number of sectors of zeros that follow the bytes of a `.disk` file on the disk of its test
DISK_SECTORS=4

# C programs. Each one prints its results, and the output must equal the
# output of the same C file built for the computer that runs the tests.
include programs.mk

# The flags of the build for this computer. The optimizer is off: a mistake
# in a test that C leaves undefined must not make the two outputs differ.
# A `char` of Alm is signed, and one of Arm is not.
HOST_CCFLAGS=-std=c11 -O0 -fwrapv -fno-strict-aliasing -fsigned-char -Wall -Wextra

# The compiler of the C suite, which also links, and its library
C_CC=$(TCC)
C_LIBS=$(LIBTCC1)

# The addresses of a firmware image: the text in the boot ROM, the data in RAM
C_LDFLAGS=-nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000

# A C program runs many more instructions than an assembly test
C_MAX_RETIRED=50000000

# The longest session of the kernel runs about 25 million instructions
KERNEL_MAX_RETIRED=100000000

# The long assembly programs print the lines of their .expect files.
LONG_BUILD_DIR=build/long
LONG_MAX_RETIRED=20000000

.PHONY: all
all: emu-suite long-suite c-suite kernel-suite

# The development check exercises software, the real bridge routines on the
# host, and a short trace on the chip with normal, delayed and retried bus
# transactions. The complete chip suite is the default in chip/.
ifneq ($(filter check,$(MAKECMDGOALS)),)
.NOTPARALLEL:
endif
.PHONY: check emulator-disk bridge-test chip-smoke
check: all emulator-disk bridge-test chip-smoke

emulator-disk: $(ASA)
	$(MAKE) -C ../asc2-emulated
	python3 -I emulator_disk.py ../asc2-emulated/asc $(ASA)

bridge-test:
	$(MAKE) -C ../asc2-bridge/firmware/test
	python3 -I board/test_run.py

chip-smoke:
	$(MAKE) -C chip GROUPS=asm TESTS="cpu_data_move cpu_array cpu_irq_kbd cpu_icache mmu_lookup cpu_nested_trap" suite slow faults

ifeq ($(SDK),)
$(ASA): ../asc2-assembler/asa.c ../asc2-emulated/asc.h
	$(MAKE) -C ../asc2-assembler all

$(REFTRACE): ../asc2-tools/reftrace/asc_reftrace.c ../asc2-tools/reftrace/trace_common.h ../asc2-emulated/asc.h
	$(CC) $(CCFLAGS) -I$(REFTRACE_INC) -o $@ ../asc2-tools/reftrace/asc_reftrace.c
endif

# The machines with 8 MB, which the Makefile of `../asc2-tools/reftrace`
# builds. With `BOARD_8M` the two names are one.
$(sort $(TANG_REFTRACE) $(REFTRACE_8M)): ../asc2-tools/reftrace/asc_reftrace.c ../asc2-tools/reftrace/trace_common.h ../asc2-emulated/asc.h
	$(MAKE) -C ../asc2-tools/reftrace $(notdir $@)

$(EMU_BUILD_DIR)/%.bin: asm/%.s $(ASA)
	mkdir -p $(EMU_BUILD_DIR)
	$(ASA) $< $@

$(EMU_BUILD_DIR)/%.img: asm/%.disk
	mkdir -p $(EMU_BUILD_DIR)
	cp $< $@
	dd if=/dev/zero bs=4096 count=$(DISK_SECTORS) >> $@ 2> /dev/null

# A test may come with files of the same name: `.events` with the bytes of
# the keyboard, `.in` with the input of the console, `.expect` with the output
# that the console must show, `.disk` with the first bytes of the disk, `.bus`
# with the requests that the CPU must send on the bus, `.frame` with what the
# screen must show at the end, and `.stop` with the line that the runner must
# print first when the CPU stops, before the last instructions of a double
# fault. An `.events` file may also press the button.
.PHONY: emu-suite
emu-suite: $(REFTRACE) \
           $(addprefix $(EMU_BUILD_DIR)/,$(addsuffix .bin,$(EMU_TESTS) $(EMU_DOUBLE_FAULT_TESTS))) \
           $(patsubst asm/%.disk,$(EMU_BUILD_DIR)/%.img,$(wildcard asm/*.disk))
	@for test in $(EMU_TESTS) $(EMU_DOUBLE_FAULT_TESTS); do \
		args=""; \
		if [ -f asm/$$test.events ]; then args="$$args -e asm/$$test.events"; fi; \
		if [ -f asm/$$test.in ]; then args="$$args -i asm/$$test.in"; fi; \
		if [ -f asm/$$test.expect ]; then args="$$args -o $(EMU_BUILD_DIR)/$$test.out"; fi; \
		if [ -f asm/$$test.disk ]; then args="$$args -d $(EMU_BUILD_DIR)/$$test.img"; fi; \
		if [ -f asm/$$test.bus ]; then args="$$args -b $(EMU_BUILD_DIR)/$$test.bus"; fi; \
		if [ -f asm/$$test.frame ]; then args="$$args -f $(EMU_BUILD_DIR)/$$test.frame"; fi; \
		expected=0; \
		case " $(EMU_DOUBLE_FAULT_TESTS) " in *" $$test "*) expected=3;; esac; \
		$(REFTRACE) $(REFTRACE_FLAGS) $$args $(EMU_BUILD_DIR)/$$test.bin 2> $(EMU_BUILD_DIR)/$$test.log; \
		status=$$?; \
		if [ $$status -ne $$expected ]; then \
			cat $(EMU_BUILD_DIR)/$$test.log; \
			echo "FAILED: $$test (status $$status, expected $$expected)"; \
			exit 1; \
		fi; \
		if [ -f asm/$$test.expect ] && ! cmp -s asm/$$test.expect $(EMU_BUILD_DIR)/$$test.out; then \
			echo "FAILED: $$test (the console output differs from asm/$$test.expect)"; \
			exit 1; \
		fi; \
		if [ -f asm/$$test.bus ] && ! cmp -s asm/$$test.bus $(EMU_BUILD_DIR)/$$test.bus; then \
			echo "FAILED: $$test (the bus requests differ from asm/$$test.bus)"; \
			exit 1; \
		fi; \
		if [ -f asm/$$test.frame ] && ! cmp -s asm/$$test.frame $(EMU_BUILD_DIR)/$$test.frame; then \
			echo "FAILED: $$test (the screen differs from asm/$$test.frame)"; \
			exit 1; \
		fi; \
		if [ -f asm/$$test.stop ] && ! head -n 1 $(EMU_BUILD_DIR)/$$test.log | cmp -s asm/$$test.stop -; then \
			echo "FAILED: $$test (the stop differs from asm/$$test.stop)"; \
			exit 1; \
		fi; \
		echo "passed: $$test"; \
	done

# The long programs. `dot4_expect.py` computes the sums of two of them once
# more, without `dot4` and without `mul`, and `array_expect.py` the total of
# `array_random` by the rules of the instructions of the array.
.PHONY: long-suite
long-suite: $(REFTRACE) $(ASA)
	@mkdir -p $(LONG_BUILD_DIR)
	@for name in random irq; do \
		if ! python3 -I long/dot4_expect.py $$name | cmp -s - long/dot4_$$name.expect; then \
			echo "FAILED: long/dot4_$$name (long/dot4_$$name.expect differs from the output of long/dot4_expect.py)"; \
			exit 1; \
		fi; \
	done
	@if ! python3 -I long/array_expect.py | cmp -s - long/array_random.expect; then \
		echo "FAILED: long/array_random (long/array_random.expect differs from the output of long/array_expect.py)"; \
		exit 1; \
	fi
	@for test in $(LONG_TESTS); do \
		$(ASA) long/$$test.s $(LONG_BUILD_DIR)/$$test.bin || exit 1; \
		$(REFTRACE) $(REFTRACE_FLAGS) -n $(LONG_MAX_RETIRED) -o $(LONG_BUILD_DIR)/$$test.out $(LONG_BUILD_DIR)/$$test.bin \
		  2> $(LONG_BUILD_DIR)/$$test.log; \
		status=$$?; \
		if [ $$status -ne 0 ]; then \
			cat $(LONG_BUILD_DIR)/$$test.log; \
			echo "FAILED: long/$$test (status $$status)"; \
			exit 1; \
		fi; \
		if ! cmp -s long/$$test.expect $(LONG_BUILD_DIR)/$$test.out; then \
			echo "FAILED: long/$$test (the console output differs from long/$$test.expect)"; \
			exit 1; \
		fi; \
		echo "passed: long/$$test"; \
	done

# With SDK the tools are the package's, and the targets that build them
# do nothing.
.PHONY: tcc elf2fw rach2 llvm
ifeq ($(SDK),)
# TinyCC's make builds the assembler too when it is missing, so the one of
# $(ASA) above runs first and alone.
tcc: $(ASA)
	$(MAKE) -C $(TCC_DIR) all

elf2fw:
	$(MAKE) -C ../asc2-tools/elf2fw all

# rach2 builds TinyCC by its own make, which must not run beside the one of
# `tcc`: both would unpack and patch the same tree.
rach2: tcc
	$(MAKE) -C $(RACH2_DIR) all

# The kernel and its disks, built by clang. The tools that the build of rach2
# runs are built first, by their own makes: the variables of this make reach
# every make below it, and TinyCC's must not take clang for its compiler.
llvm:
	@if [ ! -x $(LLVM_DIR)/build/bin/clang ] || [ ! -f $(CLANG_RT) ]; then \
		echo "FAILED: clang or its runtime library is not built; run make in ../asc2-llvm first"; \
		exit 1; \
	fi
else
tcc elf2fw llvm:

rach2:
	$(MAKE) -C $(RACH2_DIR) BUILD_DIR=$(RACH2_BUILD_DIR) $(RACH2_TOOLS) TCC=$(TCC) LIBTCC1=$(LIBTCC1) \
	  $(RACH2_BUILD_DIR)/rach2.bin $(RACH2_BUILD_DIR)/system.img $(RACH2_BUILD_DIR)/tests/disk.img
endif

.PHONY: clang-rach2
clang-rach2: llvm elf2fw $(ASA)
	$(if $(SDK),,$(MAKE) -C ../asc2-tools/krffs all)
	$(MAKE) -C $(RACH2_DIR) BUILD_DIR=$(abspath $(CLANG_BUILD_DIR))/rach2 $(RACH2_TOOLS) \
	  TCC="$(CLANG)" LIBTCC1=$(CLANG_RT) KERNEL_LDFLAGS="$(CLANG_LDFLAGS)" \
	  PROGRAM_LDFLAGS="$(CLANG_PROGRAM_LDFLAGS)" TOOLCHAIN="$(CLANG_TOOLCHAIN)" \
	  $(abspath $(CLANG_BUILD_DIR))/rach2/rach2.bin \
	  $(abspath $(CLANG_BUILD_DIR))/rach2/system.img \
	  $(abspath $(CLANG_BUILD_DIR))/rach2/tests/disk.img

# The C suite and the kernel suite, built by clang and `ld.lld`
.PHONY: clang-suite
clang-suite: clang-c-suite clang-kernel-suite

# The kernel and its disks, built by alm-elf-gcc
.PHONY: gcc gcc-rach2
gcc: llvm
	@if [ ! -x $(GCC_DRIVER) ] || [ ! -f "$(LIBGCC)" ]; then \
		echo "FAILED: alm-elf-gcc or libgcc is not built; run make in ../asc2-gcc first"; \
		exit 1; \
	fi

gcc-rach2: gcc elf2fw $(ASA)
	$(if $(SDK),,$(MAKE) -C ../asc2-tools/krffs all)
	$(MAKE) -C $(RACH2_DIR) BUILD_DIR=$(abspath $(GCC_BUILD_DIR))/rach2 $(RACH2_TOOLS) \
	  TCC="$(ALM_GCC)" LIBTCC1=$(LIBGCC) KERNEL_LDFLAGS="$(CLANG_LDFLAGS)" \
	  PROGRAM_LDFLAGS="$(CLANG_PROGRAM_LDFLAGS)" TOOLCHAIN="$(GCC_TOOLCHAIN)" \
	  $(abspath $(GCC_BUILD_DIR))/rach2/rach2.bin \
	  $(abspath $(GCC_BUILD_DIR))/rach2/system.img \
	  $(abspath $(GCC_BUILD_DIR))/rach2/tests/disk.img

# The C suite and the kernel suite, built by alm-elf-gcc and `ld.lld`
.PHONY: gcc-suite
gcc-suite: gcc-c-suite gcc-kernel-suite

# Linux without the MMU, built by clang: `linux/` boots the kernel of
# `../asc2-linux` with its programs to the shell and types a session there.
.PHONY: linux-suite
linux-suite: llvm
	$(MAKE) -C linux

# Linux with the MMU, built by clang: `linux-mmu/` boots the kernel of
# `alm_defconfig` with the BusyBox root of `../asc2-linux/rootfs` and types
# two sessions, with a reboot between them.
.PHONY: linux-mmu-suite
linux-mmu-suite: llvm
	$(MAKE) -C linux-mmu

# The names of the C tests, for the checks that read the ELFs of the suite
.PHONY: print-c-tests
print-c-tests:
	@echo $(C_TESTS)

# A C test is `c/name.c`. If a part of it is written in assembly, the part is
# `c/name_asm.s`, and `c/name_host.c` has the same functions in C for the
# build on this computer.
#
# `clang-c-suite` builds the same tests with clang into `build/clang/c` and
# checks them in the same way, and `gcc-c-suite` with alm-elf-gcc into
# `build/gcc/c`.
.PHONY: c-suite clang-c-suite gcc-c-suite
c-suite: tcc
clang-c-suite: llvm
clang-c-suite: C_CC=$(CLANG)
clang-c-suite: C_LDFLAGS=$(CLANG_LDFLAGS)
clang-c-suite: C_LIBS=$(CLANG_RT)
clang-c-suite: C_BUILD_DIR=$(CLANG_BUILD_DIR)/c
gcc-c-suite: gcc
gcc-c-suite: C_CC=$(ALM_GCC)
gcc-c-suite: C_LDFLAGS=$(CLANG_LDFLAGS)
gcc-c-suite: C_LIBS=$(LIBGCC)
gcc-c-suite: C_BUILD_DIR=$(GCC_BUILD_DIR)/c
c-suite clang-c-suite gcc-c-suite: elf2fw $(ASA) $(REFTRACE)
	@mkdir -p $(C_BUILD_DIR)
	@$(ASA) -c c/start.s $(C_BUILD_DIR)/start.o
	@$(ASA) -c c/console.s $(C_BUILD_DIR)/console.o
	@$(C_CC) -c -o $(C_BUILD_DIR)/out.o c/out.c
	@for test in $(C_TESTS); do \
		objs="$(C_BUILD_DIR)/$$test.o"; \
		host_srcs="c/$$test.c"; \
		$(C_CC) -c -o $(C_BUILD_DIR)/$$test.o c/$$test.c || exit 1; \
		if [ -f c/$${test}_asm.s ]; then \
			$(ASA) -c c/$${test}_asm.s $(C_BUILD_DIR)/$${test}_asm.o || exit 1; \
			objs="$$objs $(C_BUILD_DIR)/$${test}_asm.o"; \
			host_srcs="$$host_srcs c/$${test}_host.c"; \
		fi; \
		$(C_CC) $(C_LDFLAGS) -o $(C_BUILD_DIR)/$$test.elf \
			$(C_BUILD_DIR)/start.o $$objs $(C_BUILD_DIR)/out.o $(C_BUILD_DIR)/console.o $(C_LIBS) || exit 1; \
		$(ELF2FW) $(C_BUILD_DIR)/$$test.elf $(C_BUILD_DIR)/$$test.bin || exit 1; \
		$(CC) $(HOST_CCFLAGS) -o $(C_BUILD_DIR)/$$test.host $$host_srcs c/out.c c/host.c || exit 1; \
		$(C_BUILD_DIR)/$$test.host > $(C_BUILD_DIR)/$$test.expect || exit 1; \
		$(REFTRACE) $(REFTRACE_FLAGS) -n $(C_MAX_RETIRED) -o $(C_BUILD_DIR)/$$test.out $(C_BUILD_DIR)/$$test.bin 2> $(C_BUILD_DIR)/$$test.log; \
		status=$$?; \
		if [ $$status -ne 0 ]; then \
			cat $(C_BUILD_DIR)/$$test.log; \
			echo "FAILED: c/$$test (status $$status)"; \
			exit 1; \
		fi; \
		if ! cmp -s $(C_BUILD_DIR)/$$test.expect $(C_BUILD_DIR)/$$test.out; then \
			echo "FAILED: c/$$test (the output differs from the output of the build on this computer)"; \
			echo "Compare $(C_BUILD_DIR)/$$test.expect and $(C_BUILD_DIR)/$$test.out"; \
			exit 1; \
		fi; \
		echo "passed: c/$$test"; \
	done

# Boots the kernel with the disk $(2) and types the lines of
# `kernel/$(1).in`. The run must end with the status $(3), and it leaves
# what the console has shown in `$(1).out` and its disk in `$(1).img`. The
# file system of that disk must be sound.
define RUN_SESSION
	$(REFTRACE) $(REFTRACE_FLAGS) -n $(KERNEL_MAX_RETIRED) -d $(2) -s $(KERNEL_BUILD_DIR)/$(1).img \
	  -i kernel/$(1).in -o $(KERNEL_BUILD_DIR)/$(1).out $(KERNEL) 2> $(KERNEL_BUILD_DIR)/$(1).log; \
	status=$$?; \
	if [ $$status -ne $(3) ]; then \
		cat $(KERNEL_BUILD_DIR)/$(1).log; \
		tail -5 $(KERNEL_BUILD_DIR)/$(1).out; \
		echo "FAILED: kernel/$(1) (status $$status, expected $(3))"; \
		exit 1; \
	fi; \
	if ! $(KRFFS) check $(KERNEL_BUILD_DIR)/$(1).img > $(KERNEL_BUILD_DIR)/$(1).check 2>&1; then \
		tail -5 $(KERNEL_BUILD_DIR)/$(1).check; \
		echo "FAILED: kernel/$(1) (the file system of $(KERNEL_BUILD_DIR)/$(1).img is broken)"; \
		exit 1; \
	fi
endef

# The expected file `$(1)` of a session: the one in $(KERNEL_EXPECT_DIR)
# when it is there, else the one in `kernel`. A program built by clang has
# other sizes than one built by TinyCC, and the lines that print them differ.
# The presses of the showcase are looked up the same way, since the time a
# program takes to load decides which press reaches it.
KERNEL_EXPECT_DIR=kernel
expect=$(firstword $(wildcard $(KERNEL_EXPECT_DIR)/$(1)) kernel/$(1))

# Compares the file $(2) with the file $(3); $(4) says what they are.
define COMPARE
	if ! cmp -s $(2) $(3); then \
		echo "FAILED: kernel/$(1) ($(4))"; \
		echo "Compare $(2) and $(3)"; \
		exit 1; \
	fi
endef

# The kernel boots three times, each time with typed lines, and the console
# must show the lines of an `.expect` file.
# * `shell`: the shell and the utilities. The copy of `ish` that the session
#   makes on the disk must have the bytes of `ish`.
# * `again`: a second boot from the disk that `shell` has left. `ls` must
#   print what `asc_krffs` lists on that disk; the lines of a listing start
#   with a space, and the other lines are in `kernel/again.expect`. The shell
#   ends with the exit code of its last command, which is 3, so the run fails.
# * `tests`: the programs that check the kernel. They must leave the disk
#   with the files that it had.
# * `edit`: the editor `ed` makes a file, changes it, writes it, and reads it
#   again; `cat` prints what is on the disk.
#
# `clang-kernel-suite` runs the same sessions on the kernel and the disks that
# clang has built into `build/clang/rach2`, and leaves them in
# `build/clang/kernel`, and `gcc-kernel-suite` on those of alm-elf-gcc,
# with the expected files of `kernel/gcc`.
.PHONY: kernel-suite clang-kernel-suite gcc-kernel-suite
kernel-suite: rach2
clang-kernel-suite: clang-rach2
clang-kernel-suite: RACH2_BUILD_DIR=$(CLANG_BUILD_DIR)/rach2
clang-kernel-suite: KERNEL_BUILD_DIR=$(CLANG_BUILD_DIR)/kernel
clang-kernel-suite: KERNEL_EXPECT_DIR=kernel/clang
gcc-kernel-suite: gcc-rach2
gcc-kernel-suite: RACH2_BUILD_DIR=$(GCC_BUILD_DIR)/rach2
gcc-kernel-suite: KERNEL_BUILD_DIR=$(GCC_BUILD_DIR)/kernel
gcc-kernel-suite: KERNEL_EXPECT_DIR=kernel/gcc
kernel-suite clang-kernel-suite gcc-kernel-suite: $(REFTRACE)
	@mkdir -p $(KERNEL_BUILD_DIR)
	@$(call RUN_SESSION,shell,$(KERNEL_DISK),0); \
	$(call COMPARE,shell,$(call expect,shell.expect),$(KERNEL_BUILD_DIR)/shell.out,the console output differs); \
	$(KRFFS) get $(KERNEL_BUILD_DIR)/shell.img copy $(KERNEL_BUILD_DIR)/shell.copy || exit 1; \
	$(call COMPARE,shell,$(RACH2_BUILD_DIR)/bin/ish,$(KERNEL_BUILD_DIR)/shell.copy,the copy of a file differs from the file); \
	echo "passed: kernel/shell"
	@$(call RUN_SESSION,again,$(KERNEL_BUILD_DIR)/shell.img,1); \
	$(KRFFS) list $(KERNEL_BUILD_DIR)/shell.img > $(KERNEL_BUILD_DIR)/again.list || exit 1; \
	grep '^ ' $(KERNEL_BUILD_DIR)/again.out > $(KERNEL_BUILD_DIR)/again.ls; \
	grep -v '^ ' $(KERNEL_BUILD_DIR)/again.out > $(KERNEL_BUILD_DIR)/again.rest; \
	$(call COMPARE,again,$(KERNEL_BUILD_DIR)/again.list,$(KERNEL_BUILD_DIR)/again.ls,ls does not print the files of the disk); \
	$(call COMPARE,again,$(call expect,again.expect),$(KERNEL_BUILD_DIR)/again.rest,the console output differs); \
	echo "passed: kernel/again"
	@$(call RUN_SESSION,tests,$(KERNEL_DISK),0); \
	$(call COMPARE,tests,$(call expect,tests.expect),$(KERNEL_BUILD_DIR)/tests.out,the console output differs); \
	$(KRFFS) list $(KERNEL_DISK) > $(KERNEL_BUILD_DIR)/tests.before || exit 1; \
	$(KRFFS) list $(KERNEL_BUILD_DIR)/tests.img > $(KERNEL_BUILD_DIR)/tests.after || exit 1; \
	$(call COMPARE,tests,$(KERNEL_BUILD_DIR)/tests.before,$(KERNEL_BUILD_DIR)/tests.after,the tests have left other files on the disk); \
	echo "passed: kernel/tests"
	@$(call RUN_SESSION,edit,$(KERNEL_DISK),0); \
	$(call COMPARE,edit,$(call expect,edit.expect),$(KERNEL_BUILD_DIR)/edit.out,the console output differs); \
	echo "passed: kernel/edit"
	@$(REFTRACE) $(REFTRACE_FLAGS) -n $(KERNEL_MAX_RETIRED) -d $(KERNEL_DISK) -e kernel/screen.events -i kernel/screen.in \
	  -o $(KERNEL_BUILD_DIR)/screen.out -f $(KERNEL_BUILD_DIR)/screen.frame -m $(KERNEL_BUILD_DIR)/screen.film $(KERNEL) \
	  2> $(KERNEL_BUILD_DIR)/screen.log || { cat $(KERNEL_BUILD_DIR)/screen.log; echo "FAILED: kernel/screen"; exit 1; }; \
	$(call COMPARE,screen,$(call expect,screen.expect),$(KERNEL_BUILD_DIR)/screen.out,the console output differs); \
	$(call COMPARE,screen,$(call expect,screen.frame),$(KERNEL_BUILD_DIR)/screen.frame,the screen does not show the console at the end); \
	python3 -I kernel/has_frame.py $(KERNEL_BUILD_DIR)/screen.film ../asc2-demos/scenes.frame || \
	  { echo "FAILED: kernel/screen (the scenes have drawn other pixels than on the bare machine)"; exit 1; }; \
	echo "passed: kernel/screen (the scenes and the game run from the shell, and the console has the screen again)"
	@$(REFTRACE) $(REFTRACE_FLAGS) -n $(KERNEL_MAX_RETIRED) -d $(SHOWCASE_DISK) -e $(call expect,showcase.events) -i kernel/showcase.in \
	  -o $(KERNEL_BUILD_DIR)/showcase.out -f $(KERNEL_BUILD_DIR)/showcase.frame $(KERNEL) \
	  2> $(KERNEL_BUILD_DIR)/showcase.log || { cat $(KERNEL_BUILD_DIR)/showcase.log; echo "FAILED: kernel/showcase"; exit 1; }; \
	$(call COMPARE,showcase,$(call expect,showcase.expect),$(KERNEL_BUILD_DIR)/showcase.out,the console output differs); \
	$(call COMPARE,showcase,$(call expect,showcase.frame),$(KERNEL_BUILD_DIR)/showcase.frame,the screen does not show the console at the end); \
	echo "passed: kernel/showcase (the programs of the showcase run from the shell and end with a hold of the button)"
	@$(REFTRACE) $(REFTRACE_FLAGS) -n $(KERNEL_MAX_RETIRED) -d $(SHOWCASE_DISK) -i kernel/tour.in \
	  -o $(KERNEL_BUILD_DIR)/tour.out -f $(KERNEL_BUILD_DIR)/tour.frame $(KERNEL) \
	  2> $(KERNEL_BUILD_DIR)/tour.log || { cat $(KERNEL_BUILD_DIR)/tour.log; echo "FAILED: kernel/tour"; exit 1; }; \
	$(call COMPARE,tour,$(call expect,tour.expect),$(KERNEL_BUILD_DIR)/tour.out,the console output differs); \
	$(call COMPARE,tour,$(call expect,tour.frame),$(KERNEL_BUILD_DIR)/tour.frame,the screen does not show the console at the end); \
	echo "passed: kernel/tour (the tour starts every program of the showcase, and each one shows itself and ends with nobody at the button)"

# `kernel/screen` runs the two programs of the disk that take the screen:
# `scenes`, whose last picture must be the one of the bare machine
# (`../asc2-demos/scenes.frame`), and the game `burkut` with the presses of
# `kernel/screen.events`. At the end the screen must show the console again.
#
# `kernel/showcase` runs the other programs that take the screen, from the
# disk of the machine itself (the disk of the tests has no room for them), one
# after another, with the presses of `kernel/showcase.events`: each one is taken
# through its pictures and ended with a hold of the button. The lines that
# they print must be the same, the speeds among them: the clock of the
# emulator counts instructions. The session runs on the emulator only: the
# speeds of the board are other numbers. What a program prints depends on
# when a press reaches it, and so on how long the programs before it took
# to load: after a change of the disk or of the kernel the lines differ.
# Look at the difference then, and if it is what the programs should say,
# copy `build/kernel/showcase.out` and `showcase.frame` over the two files.
# The benchmark `mark` ends the session; it needs no press, and its points
# are the ones of the emulator, far from the 1000 of the board.
#
# `kernel/tour` runs the program `tour` with no press at all: it starts the
# programs of the showcase one after another, and each one goes through its
# pictures and ends by itself. Its lines change for the same reasons, and
# the files to copy then are `build/kernel/tour.out` and `tour.frame`.

# Boots xv6 with the disk $(2) and types the lines of `xv6/$(1).in`, if there
# is such a file. The console must print the text $(3) within $(4)
# instructions, and the runner ends the run there. The run leaves what the
# console has shown in `$(1).out`, with a new line after its last byte, the
# number of its instructions in `$(1).count`, and its disk in `$(1).img`.
define RUN_XV6
	$(XV6_REFTRACE) $(REFTRACE_FLAGS) -c -u $(3) -n $(4) -d $(2) -s $(XV6_RUN_DIR)/$(1).img \
	  $(if $(wildcard xv6/$(1).in),-i xv6/$(1).in) -o $(XV6_RUN_DIR)/$(1).out $(XV6) \
	  > $(XV6_RUN_DIR)/$(1).count 2> $(XV6_RUN_DIR)/$(1).log; \
	status=$$?; \
	echo >> $(XV6_RUN_DIR)/$(1).out; \
	if [ $$status -ne 0 ]; then \
		cat $(XV6_RUN_DIR)/$(1).log; \
		tail -5 $(XV6_RUN_DIR)/$(1).out; \
		echo "FAILED: xv6/$(1) (status $$status)"; \
		exit 1; \
	fi
endef

# Compares the file $(2) with the file $(3); $(4) says what they are. The
# files go with the directory of the run, so a difference is printed.
define COMPARE_XV6
	if ! cmp -s $(2) $(3); then \
		diff $(2) $(3) | head -n 20; \
		echo "FAILED: xv6/$(1) ($(4))"; \
		exit 1; \
	fi
endef

# Compares what the session $(1) has shown in two parts. The lines of `ls`
# must be those of `$(1).list`, which `xv6/disk.py` has read from the disk:
# the sizes of the programs change with every change of their code, and so
# they are in no file here. The other lines must be those of
# `xv6/$(1).expect`.
define COMPARE_XV6_SESSION
	grep $(XV6_LS_LINE) $(XV6_RUN_DIR)/$(1).out > $(XV6_RUN_DIR)/$(1).ls; \
	grep -v $(XV6_LS_LINE) $(XV6_RUN_DIR)/$(1).out > $(XV6_RUN_DIR)/$(1).rest; \
	$(call COMPARE_XV6,$(1),$(XV6_RUN_DIR)/$(1).list,$(XV6_RUN_DIR)/$(1).ls,ls does not print the files of the disk); \
	$(call COMPARE_XV6,$(1),xv6/$(1).expect,$(XV6_RUN_DIR)/$(1).rest,the console output differs)
endef

# xv6 boots five times, and the console must show the lines of an `.expect`
# file each time.
# * `boot`: the first boot, from the disk of `mkfs`, with nothing typed. The
#   run ends at the first prompt of the shell, and the line of the suite
#   gives its number of instructions.
# * `damaged`: a boot from the disk of `mkfs` whose log header names 30
#   blocks, one more than the log holds. The kernel must panic at the header
#   and halt with the code of a panic, 0xdead, and leave the disk as it was.
#   The run goes to the halt, and the return addresses that the panic prints
#   are left out of the comparison: they move with every change of the code.
# * `shell`: a boot from the disk that `boot` has left, and commands at the
#   shell. One of them copies a file. On the disk that the run leaves, the
#   copy must have the bytes of the file and two of its blocks in one sector:
#   the disk writes whole sectors, and the write of the second block must
#   keep the first.
# * `again`: a boot from the disk that `shell` has left. `ls` must print the
#   files of that disk, and `cat` the copy.
# * `usertests`: the tests of xv6 for its system calls. The shell makes a
#   file `partload` first, a name that a test of exec uses, and the file must
#   keep its text. The kernel prints a line for every process that it kills,
#   and the addresses in it move with every change of the compiler: they are
#   left out of the comparison.
# The sessions run in one shell, in a directory of their own that the shell
# removes as it leaves, whether a session fails, a signal stops it, or all
# pass. This target is not a part of `make`: `usertests` runs for minutes.
.PHONY: xv6-suite
xv6-suite:
	@$(MAKE) -C $(XV6_DIR) all
	@mkdir -p build/tmp && run=$$(mktemp -d build/tmp/xv6-suite.XXXXXX) || exit 1; \
	trap 'rm -rf "$$run"' EXIT; \
	trap 'exit 1' HUP INT TERM; \
	$(call RUN_XV6,boot,$(XV6_DISK),'$$ ',$(XV6_MAX_RETIRED)); \
	$(call COMPARE_XV6,boot,xv6/boot.expect,$(XV6_RUN_DIR)/boot.out,the console output differs); \
	count=$$(sed -n 's/^retired \([1-9][0-9]*\)$$/\1/p' $(XV6_RUN_DIR)/boot.count); \
	if [ -z "$$count" ] || ! printf 'retired %s\n' "$$count" | cmp -s - $(XV6_RUN_DIR)/boot.count; then \
		echo "FAILED: xv6/boot (the count is '$$(cat $(XV6_RUN_DIR)/boot.count)', not one line 'retired N' with N above 0)"; \
		exit 1; \
	fi; \
	echo "passed: xv6/boot ($$count instructions to the first prompt of the shell)"; \
	cp $(XV6_DISK) $(XV6_RUN_DIR)/damaged.disk; \
	printf '\036\0\0\0' | dd of=$(XV6_RUN_DIR)/damaged.disk bs=1 seek=1024 conv=notrunc 2> /dev/null; \
	$(XV6_REFTRACE) $(REFTRACE_FLAGS) -n $(XV6_MAX_RETIRED) -d $(XV6_RUN_DIR)/damaged.disk \
	  -s $(XV6_RUN_DIR)/damaged.img -o $(XV6_RUN_DIR)/damaged.out $(XV6) 2> $(XV6_RUN_DIR)/damaged.log; \
	status=$$?; \
	if [ $$status -ne 1 ] || ! grep -q 'failure code 57005 (0xdead)' $(XV6_RUN_DIR)/damaged.log; then \
		cat $(XV6_RUN_DIR)/damaged.log; \
		tail -5 $(XV6_RUN_DIR)/damaged.out; \
		echo "FAILED: xv6/damaged (status $$status, not the halt of a panic)"; \
		exit 1; \
	fi; \
	sed '/^\( [0-9a-f][0-9a-f]*\)\{10\}$$/s/[0-9a-f][0-9a-f]*/?/g' $(XV6_RUN_DIR)/damaged.out > $(XV6_RUN_DIR)/damaged.lines; \
	$(call COMPARE_XV6,damaged,xv6/damaged.expect,$(XV6_RUN_DIR)/damaged.lines,the console output differs); \
	$(call COMPARE_XV6,damaged,$(XV6_RUN_DIR)/damaged.disk,$(XV6_RUN_DIR)/damaged.img,the kernel wrote to the disk); \
	echo "passed: xv6/damaged"; \
	$(call RUN_XV6,shell,$(XV6_RUN_DIR)/boot.img,'$(XV6_END)',$(XV6_MAX_RETIRED)); \
	{ python3 -I xv6/disk.py ls $(XV6_RUN_DIR)/boot.img / && \
	  python3 -I xv6/disk.py ls $(XV6_RUN_DIR)/shell.img dir; } > $(XV6_RUN_DIR)/shell.list || exit 1; \
	$(call COMPARE_XV6_SESSION,shell); \
	python3 -I xv6/disk.py cat $(XV6_RUN_DIR)/shell.img dir/copy > $(XV6_RUN_DIR)/shell.copy || exit 1; \
	$(call COMPARE_XV6,shell,$(XV6_DIR)/README,$(XV6_RUN_DIR)/shell.copy,the copy of a file differs from the file); \
	python3 -I xv6/disk.py sectors $(XV6_RUN_DIR)/shell.img dir/copy > $(XV6_RUN_DIR)/shell.sectors || exit 1; \
	if [ -z "$$(uniq -d $(XV6_RUN_DIR)/shell.sectors)" ]; then \
		echo "FAILED: xv6/shell (no two blocks of the copy are in one sector of the disk)"; \
		exit 1; \
	fi; \
	echo "passed: xv6/shell"; \
	$(call RUN_XV6,again,$(XV6_RUN_DIR)/shell.img,'$(XV6_END)',$(XV6_MAX_RETIRED)); \
	{ python3 -I xv6/disk.py ls $(XV6_RUN_DIR)/shell.img / && \
	  python3 -I xv6/disk.py ls $(XV6_RUN_DIR)/shell.img dir; } > $(XV6_RUN_DIR)/again.list || exit 1; \
	$(call COMPARE_XV6_SESSION,again); \
	echo "passed: xv6/again"; \
	$(call RUN_XV6,usertests,$(XV6_RUN_DIR)/boot.img,'$(XV6_END)',$(XV6_USERTESTS_MAX_RETIRED)); \
	sed 's/ ip 0x[0-9a-f]*/ ip 0x?/' $(XV6_RUN_DIR)/usertests.out > $(XV6_RUN_DIR)/usertests.lines; \
	$(call COMPARE_XV6,usertests,xv6/usertests.expect,$(XV6_RUN_DIR)/usertests.lines,the console output differs); \
	echo "passed: xv6/usertests"

# The scheduler of the kernel, measured (`sys/proc/slice.c` there). The
# program `load` runs under three kernels: one that gives every process a
# long turn, one that gives a short turn, and one whose network chooses. Each
# kernel prints its counts at the end. The emulator is built with a disk
# that takes 2500 instructions for a command, about a third of a period of
# the timer, as the flash of the Pico does on the board; with the usual 16
# instructions no process would ever wait for the disk. `FIRST_WEIGHTS=0`
# lets the network start from zeros: `make measure FIRST_WEIGHTS=0` is the
# run that the weights of the kernel come from.
MEASURE_BUILD_DIR=build/measure
MEASURE_DISK_STEPS=2500
FIRST_WEIGHTS=

.PHONY: measure
# The Makefile of rach2 is called through RACH2_MAKE, a name other than MAKE:
# make runs a line that names MAKE even under -n or -t, and the loop removes
# the builds before it makes them anew; under another name it only prints
# the line then. The path is checked for a space, a tab or a new line as
# given, since abspath drops one at its end, and as a whole path, before the
# folder is made; the folder that opening it finds (cd -P: a link is resolved
# before the ".." after it) is checked the same way after mkdir -p and before
# anything is built or removed in it, and every path is taken from it, so the
# builds of rach2 and the runs use one folder. The "." after pwd keeps a new
# line at the end of that folder's name, which $(...) would drop.
RACH2_MAKE=$(MAKE)
measure:
	@case "$(MEASURE_BUILD_DIR)" in ""|*[[:space:]]*) echo "FAILED: measure (MEASURE_BUILD_DIR='$(MEASURE_BUILD_DIR)' is empty or has a space, a tab or a new line, which the Makefile of rach2 takes as two names; nothing was made or removed)"; exit 1;; esac
	@case "$(abspath $(MEASURE_BUILD_DIR))" in *[[:space:]]*) echo "FAILED: measure ($(MEASURE_BUILD_DIR) in $(CURDIR) has a space, a tab or a new line, which the Makefile of rach2 takes as two names; nothing was made or removed)"; exit 1;; esac
	@mkdir -p "$(MEASURE_BUILD_DIR)"
	@top=$$(cd -P "$(MEASURE_BUILD_DIR)" && pwd -P && echo .) || exit 1; top=$${top%.}; top=$${top%?}; \
	python3 -c 'import sys; bad = "*?[]\x27\x22\x5c;&|<>(){}!~\x60$$#:%="; sys.exit(1 if any(c.isspace() or c in bad for c in sys.argv[1]) else 0)' "$$top" \
	  || { echo "FAILED: measure ($(MEASURE_BUILD_DIR) is $$top, which has a space or a character such as [, a quote or a colon that the Makefile of rach2 refuses; nothing was built or removed)"; exit 1; }; \
	$(CC) $(CCFLAGS) -O2 -DRP_DISK_STEPS=$(MEASURE_DISK_STEPS) "-I$(REFTRACE_INC)" -o "$$top/asc_reftrace" ../asc2-tools/reftrace/asc_reftrace.c || exit 1; \
	for policy in 0 1 2; do \
		dir="$$top/policy$$policy"; \
		rm -rf "$$dir" || { echo "FAILED: measure (the old build $$dir could not be removed; nothing was built in it)"; exit 1; }; \
		$(RACH2_MAKE) -C "$(RACH2_DIR)" all BUILD_DIR="$$top/policy$$policy" \
		  KERNEL_DEFS="-DSLICE_STATS -DSLICE_POLICY=$$policy $(if $(FIRST_WEIGHTS),-DFIRST_WEIGHTS=$(FIRST_WEIGHTS))" > "$$dir.build" 2>&1 || { tail -5 "$$dir.build"; exit 1; }; \
		"$$top/asc_reftrace" $(REFTRACE_FLAGS) -n $(KERNEL_MAX_RETIRED) -d "$$dir/tests/disk.img" -s "$$dir.img" \
		  -i kernel/load.in -o "$$dir.out" "$$dir/rach2.bin" 2> "$$dir.log" || { cat "$$dir.log"; tail -5 "$$dir.out"; exit 1; }; \
		case $$policy in 0) echo "Every turn is long:";; 1) echo "Every turn is short:";; 2) echo "The network chooses:";; esac; \
		grep "^Turns\|^Right\|^Long turns\|^Waits\|^Weights" "$$dir.out"; \
	done

# The sessions of the board's kernel checks on `asc_reftrace_tang`, the
# machine of the 8 MB build, with the kernel and the disk of `kernel-suite`.
# The kernel prints 8 MB of RAM there, and what the console shows becomes
# what the board must show with `BOARD_RAM=8M`. Each session must end as it
# does in `kernel-suite`; its lines are not compared with the `.expect` files.
# `board-tang-8m` runs them with `BOARD_8M`, on `asc_reftrace_8m`, the
# machine of the build with the bridge paired.
.PHONY: board-tang
board-tang: rach2 $(TANG_REFTRACE)
board-tang: REFTRACE=$(TANG_REFTRACE)
board-tang: KERNEL_BUILD_DIR=$(BOARD_TANG_DIR)
board-tang:
	@mkdir -p $(KERNEL_BUILD_DIR)
	@$(call RUN_SESSION,shell,$(KERNEL_DISK),0)
	@$(call RUN_SESSION,again,$(KERNEL_BUILD_DIR)/shell.img,1)
	@$(call RUN_SESSION,tests,$(KERNEL_DISK),0)
	@$(REFTRACE) $(REFTRACE_FLAGS) -n $(KERNEL_MAX_RETIRED) -d $(KERNEL_DISK) -e kernel/screen.events -i kernel/screen.in \
	  -o $(KERNEL_BUILD_DIR)/screen.out -f $(KERNEL_BUILD_DIR)/screen.frame $(KERNEL) \
	  2> $(KERNEL_BUILD_DIR)/screen.log || { cat $(KERNEL_BUILD_DIR)/screen.log; echo "FAILED: kernel/screen on $(notdir $(REFTRACE))"; exit 1; }
	@echo "passed: the kernel's sessions on $(notdir $(REFTRACE)), in $(KERNEL_BUILD_DIR)"

# One invocation owns the bench for all the board goals on its command line.
# board-tang makes reference output on the emulator and needs no board.
BOARD_TARGETS=board-suite board-kernel board-tang-8m board-tang-8m-linux board-keys board-button board-screen board-regs board-lock board-gain
KEPT_DISK_DIR=kept-disks
BOARD_MAKE:=$(MAKE)
ifneq ($(firstword $(MAKEFILE_LIST)),board/suite.mk)
.PHONY: $(BOARD_TARGETS)
$(BOARD_TARGETS): board-run
.PHONY: board-run
board-run:
	@python3 -I board/run.py "$(KEPT_DISK_DIR)" "$(BOARD_MAKE)" $(filter $(BOARD_TARGETS),$(MAKECMDGOALS)) -- $(BRIDGE)
endif

# Prints what the instruction cache and the array of the dot products save:
# the requests on the bus of six small jobs, written for the chip before the
# two and for the chip with them (`gain/gain.py`). It is not a test, but every
# value that a job stores is compared with a model in Python.
.PHONY: gain
gain: $(ASA) $(REFTRACE)
	python3 -I gain/gain.py $(ASA) $(REFTRACE) build/gain

# The chip in Verilator behind a bridge with 8 MB of RAM: the kernel's
# sessions and the check of the amount, compared step by step with
# `asc_reftrace_8m` (`chip/Makefile`, `kernel-8m`)
.PHONY: chip-8m
chip-8m:
	$(MAKE) -C chip kernel-8m

# The same chip boots Linux to the shell's prompt and runs the session of
# `linux/`, compared step by step with `asc_reftrace_8m`, and prints the
# transactions of the boot on the bus (`chip/Makefile`, `linux-8m`)
.PHONY: chip-linux-8m
chip-linux-8m: llvm
	$(MAKE) -C chip linux-8m

.PHONY: chip-linux-mmu-8m
chip-linux-mmu-8m: llvm
	$(MAKE) -C chip linux-mmu-8m

# The programs of the inference suite in build/nn, as `nn/build.sh` says:
# digits of ../asc2-nn with the instruction cache on, and the jobs of
# `nn/measure.c`, each called once from `measure` of `nn/start.s`, in both
# forms of the layers.
.PHONY: nn-images
nn-images: llvm elf2fw $(ASA) $(REFTRACE)
	$(MAKE) -s -C ../asc2-nn all digits digits-conv
	sh nn/build.sh

# The inference suite: the tests of ../asc2-nn, digits and digits_conv,
# then the jobs on the emulator, each checked against the build on this
# computer, and a table of what the array of the dot products saves in one
# unit of work, the call of the job alone (`nn/run.sh`). `make nn` in `chip` runs the same programs
# on the chip.
.PHONY: nn-suite
nn-suite: nn-images
	$(MAKE) -s -C ../asc2-nn check digits-check digits-conv-check
	sh nn/run.sh emu

.PHONY: clean
clean:
	rm -rf build

# The Tang Linux recipe reads the disk of BOARD_8M_DIR unquoted, so the folder
# must be one word with no space around it
ifneq ($(words $(BOARD_8M_DIR)),1)
$(error BOARD_8M_DIR is empty or has a space, which the recipes would split: nothing was done)
endif
ifneq "$(BOARD_8M_DIR)" "$(strip $(BOARD_8M_DIR))"
$(error BOARD_8M_DIR has a space around it, which the recipes would split: nothing was done)
endif

# BOARD_LINUX_MMU_DISK and BOARD_LINUX_DISK may be set on their own, and the
# recipes of the Tang use them bare: a space would split them
ifneq ($(words $(BOARD_LINUX_MMU_DISK)),1)
$(error BOARD_LINUX_MMU_DISK is empty or has a space, which the recipes would split: nothing was done)
endif
ifneq "$(BOARD_LINUX_MMU_DISK)" "$(strip $(BOARD_LINUX_MMU_DISK))"
$(error BOARD_LINUX_MMU_DISK has a space around it, which the recipes would split: nothing was done)
endif
ifneq ($(words $(BOARD_LINUX_DISK)),1)
$(error BOARD_LINUX_DISK is empty or has a space, which the recipes would split: nothing was done)
endif
ifneq "$(BOARD_LINUX_DISK)" "$(strip $(BOARD_LINUX_DISK))"
$(error BOARD_LINUX_DISK has a space around it, which the recipes would split: nothing was done)
endif

# The folder variables listed at the top, now that all of them are set
$(if $(SDK),$(call FOLDER_CHECK,SDK))
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
# KEPT_DISK_DIR stands only inside quotes, so a space in it is kept;
# an empty one would make the kept disks' paths start at the root
$(if $(strip $(KEPT_DISK_DIR)),,$(error KEPT_DISK_DIR is empty, which would make a path start at the root: nothing was done))
# inside double quotes a quote, a "$", a backslash or a backquote would still
# break the command
$(foreach c," $$ \ `,$(if $(findstring $(c),$(KEPT_DISK_DIR)),$(error KEPT_DISK_DIR has the character $(c), which the shell would not take as it is inside quotes: nothing was done)))
