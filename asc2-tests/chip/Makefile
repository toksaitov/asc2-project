FOLDER_VARIABLES=BUILD_DIR CHIP_DIR COCOTB_BUILD_DIR COCOTB_DIR LINUX_MMU_LONG_DIR \
  LINUX_MMU_TMP_ROOT NN_DIR RACH2_DIR REFTRACE_DIR ROOT TANG_DIR TESTS_DIR \
  XV6_DIR
include ../../folders.mk

CC=gcc
CCFLAGS=-g -std=c11
VERILATOR=verilator
ASA=../../asc2-assembler/asa
# The chip: a clone of its repository beside this one (`../../chip.mk`)
ROOT=../..
# ROOT names the file read here, and CHIP_DIR and CHIP_INFO the chip and the
# info.yaml that file reads at once, so all three are checked before they are
# used, whatever the command line gave (the check above leaves a value with a
# "$" to the end)
$(call FOLDER_CHECK,ROOT)
include $(ROOT)/chip.mk
$(call FOLDER_CHECK,CHIP_DIR)
$(call FOLDER_CHECK,CHIP_INFO)
REFTRACE_DIR=../../asc2-tools/reftrace
REFTRACE=$(REFTRACE_DIR)/asc_reftrace
BUILD_DIR=build
TRACE=$(BUILD_DIR)/obj/asc_trace
# The chip behind a bridge with 8 MB of RAM, compared with `asc_reftrace_8m`
REFTRACE_8M=$(REFTRACE_DIR)/asc_reftrace_8m
TRACE_8M=$(BUILD_DIR)/obj-8m/asc_trace_8m
RAM_SIZE_8M=0x800000

# The assembly tests: `EMU_TESTS` and `EMU_DOUBLE_FAULT_TESTS`
include ../asm/tests.mk
TESTS=$(EMU_TESTS) $(EMU_DOUBLE_FAULT_TESTS)

# Number of sectors of zeros that follow the bytes of a `.disk` file on the disk of its test
DISK_SECTORS=4

# Tests that also run with an RP2040 that takes 500 clocks to answer each
# change of REQ
SLOW_TESTS=cpu_data_move mmu_lookup cpu_irq_kbd

# Tests that also run with no answer to the first attempt at every fifth
# transaction. The chip waits, tries again, and gets the answer that the
# RP2040 has kept; each access happens once.
FAULT_TESTS=cpu_data_move mmu_lookup
FAULT_PERIOD=5

# The C programs and the kernel, which `../Makefile` builds. They run for
# millions of instructions. The kernel runs the sessions of `../kernel/`
# that start from the disk of the kernel's tests.
TESTS_DIR=..
RACH2_DIR=../../asc2-rach2
KERNEL=$(RACH2_DIR)/build/rach2.bin
KERNEL_DISK=$(RACH2_DIR)/build/tests/disk.img
KERNEL_SESSIONS=shell tests

# The bounds of a long run, which a run of make may set on its command
# line: the instructions on both sides, and the clocks of the chip.
PROGRAM_MAX_RETIRED=100000000
TRACE_MAX_CLOCKS=4000000000

# The programs that the cocotb test of the chip's repository runs
# (`test/test.py` there). That repository has no assembler, so it keeps
# their images in `test/programs/`, with the `.bus`, `.stop`, and `.events`
# files of the programs that have them. The test has a small model of the
# RP2040 in Python, with RAM, the boot ROM, the high page, three registers,
# and a keyboard. So the programs for the devices of the RP2040 are not
# among them, nor is the one for the lock of the debug port, which hides
# the result of a program.
COCOTB_TESTS=cpu_data_move cpu_add_sub cpu_bitwise cpu_shift cpu_mul_dot4 cpu_dot4 cpu_array cpu_learn cpu_sat \
             cpu_branch cpu_call_ret cpu_reg_special cpu_array_user \
             cpu_excpt_invalid cpu_privilege cpu_misaligned cpu_bus_error cpu_nested_trap cpu_double_fault \
             cpu_fetch_next cpu_icache cpu_irq_pit cpu_irq_kbd \
             mmu_lookup mmu_user_fault mmu_fetch_next
COCOTB_DIR=$(CHIP_DIR)/test/programs
COCOTB_BUILD_DIR=$(BUILD_DIR)/cocotb

# The groups of programs that the targets run: the assembly tests of
# `../asm/`, the programs of `../long/`, the C programs of `../c/`, and the
# kernel. A target leaves out the programs of a group that is not named, so
# `make GROUPS=kernel programs` runs the kernel's sessions in step and
# nothing else. The jobs of the GitHub workflow share the suite in this way.
GROUPS=asm long c kernel
ifeq ($(strip $(GROUPS)),)
$(error GROUPS must name at least one of asm, long, c and kernel)
endif
ifneq ($(filter-out asm long c kernel,$(GROUPS)),)
$(error Unknown chip test group: $(filter-out asm long c kernel,$(GROUPS)))
endif

ifeq ($(filter asm,$(GROUPS)),)
TESTS=
SLOW_TESTS=
FAULT_TESTS=
endif
ifeq ($(filter kernel,$(GROUPS)),)
KERNEL_SESSIONS=
endif
include ../programs.mk
PROGRAMS=$(if $(filter long,$(GROUPS)),$(addprefix $(TESTS_DIR)/build/long/,$(addsuffix .bin,$(LONG_TESTS)))) \
         $(if $(filter c,$(GROUPS)),$(addprefix $(TESTS_DIR)/build/c/,$(addsuffix .bin,$(C_TESTS))))


.PHONY: all
all: $(if $(filter asm,$(GROUPS)),cocotb-check suite slow faults safe safe-fault lock lock-irq) debug programs own-time

# Prepare just the selected groups. Make runs this prerequisite once even when
# several comparisons use the same images. The kernel image needs no host session.
INPUTS=$(if $(filter long,$(GROUPS)),long-suite) $(if $(filter c,$(GROUPS)),c-suite)
.PHONY: inputs kernel-input
kernel-input:
	$(MAKE) -C $(TESTS_DIR) rach2

inputs: $(if $(filter kernel,$(GROUPS)),kernel-input)
ifneq ($(strip $(INPUTS)),)
	$(MAKE) -C $(TESTS_DIR) $(INPUTS)
endif

$(ASA): ../../asc2-assembler/asa.c ../../asc2-emulated/asc.h
	$(MAKE) -C ../../asc2-assembler all

$(REFTRACE): $(REFTRACE_DIR)/asc_reftrace.c $(REFTRACE_DIR)/trace_common.h ../../asc2-emulated/asc.h
	$(CC) $(CCFLAGS) -I$(abspath $(REFTRACE_DIR)) -o $@ $(REFTRACE_DIR)/asc_reftrace.c

$(REFTRACE_8M): $(REFTRACE_DIR)/asc_reftrace.c $(REFTRACE_DIR)/trace_common.h ../../asc2-emulated/asc.h
	$(MAKE) -C $(REFTRACE_DIR) asc_reftrace_8m

$(BUILD_DIR)/%.bin: ../asm/%.s $(ASA)
	@mkdir -p $(BUILD_DIR)
	$(ASA) $< $@

$(BUILD_DIR)/%.img: ../asm/%.disk
	@mkdir -p $(BUILD_DIR)
	cp $< $@
	dd if=/dev/zero bs=4096 count=$(DISK_SECTORS) >> $@ 2> /dev/null

# The chip is built with the test input that steps the timer (see `asc_soc.sv`),
# and at -O3, which runs the long programs about a tenth faster than -O2
$(TRACE): asc_trace.cpp asc_trace_top.sv $(CHIP_SRCS) $(CHIP_INFO) $(REFTRACE_DIR)/trace_common.h ../../asc2-emulated/asc.h
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)
	$(VERILATOR) --cc --exe --build -j 4 -O3 -Wall +define+ASC_TEST_TICK --top-module asc_trace_top --prefix Vchip --Mdir $(BUILD_DIR)/obj \
	  -CFLAGS "-std=c++17 -O3 -I$(abspath $(REFTRACE_DIR))" asc_trace_top.sv $(CHIP_SRCS) asc_trace.cpp -o asc_trace \
	  > $(BUILD_DIR)/build.log 2>&1 || { tail -20 $(BUILD_DIR)/build.log; exit 1; }

# The SDK simulator prints the guest console by default.
$(BUILD_DIR)/sim/asc_sim: asc_trace.cpp asc_trace_top.sv $(CHIP_SRCS) $(CHIP_INFO) $(REFTRACE_DIR)/trace_common.h ../../asc2-emulated/asc.h ../../asc2-emulated/firmware_elf.h
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)/sim
	$(VERILATOR) --cc --exe --build -j 4 -O3 -Wall +define+ASC_TEST_TICK --top-module asc_trace_top --prefix Vchip --Mdir $(BUILD_DIR)/sim \
	  -CFLAGS "-std=c++17 -O3 -DASC_SIM -I$(abspath $(REFTRACE_DIR))" $(if $(SIM_LDFLAGS),-LDFLAGS "$(SIM_LDFLAGS)") asc_trace_top.sv $(CHIP_SRCS) asc_trace.cpp -o asc_sim

$(TRACE_8M): asc_trace.cpp asc_trace_top.sv $(CHIP_SRCS) $(CHIP_INFO) $(REFTRACE_DIR)/trace_common.h ../../asc2-emulated/asc.h
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)
	$(VERILATOR) --cc --exe --build -j 4 -O3 -Wall +define+ASC_TEST_TICK --top-module asc_trace_top --prefix Vchip --Mdir $(BUILD_DIR)/obj-8m \
	  -CFLAGS "-std=c++17 -O3 -I$(abspath $(REFTRACE_DIR)) -DRAM_SIZE=$(RAM_SIZE_8M) -DPROGRAM_NAME='\"asc_trace_8m\"'" \
	  asc_trace_top.sv $(CHIP_SRCS) asc_trace.cpp -o asc_trace_8m \
	  > $(BUILD_DIR)/build-8m.log 2>&1 || { tail -20 $(BUILD_DIR)/build-8m.log; exit 1; }

.PHONY: build
build: $(TRACE) $(REFTRACE) \
       $(addprefix $(BUILD_DIR)/,$(addsuffix .bin,$(TESTS))) \
       $(patsubst ../asm/%.disk,$(BUILD_DIR)/%.img,$(wildcard ../asm/*.disk))

# Runs the tests of `TESTS` on the emulator and on the chip, the chip with
# the options of `CHIP_FLAGS`. Both must stop the same way and print the same
# trace, the same requests on the bus, the same console output, and the same
# last words. The emulator writes its last instructions to
# `$$test.last` with `-l`: without it a double fault prints them to stderr,
# which the chip does not.
define RUN_TESTS
	@mkdir -p $(BUILD_DIR)/emu $(BUILD_DIR)/$(1)
	@for test in $(2); do \
		args=""; \
		if [ -f ../asm/$$test.events ]; then args="$$args -e ../asm/$$test.events"; fi; \
		if [ -f ../asm/$$test.in ]; then args="$$args -i ../asm/$$test.in"; fi; \
		if [ -f ../asm/$$test.disk ]; then args="$$args -d $(BUILD_DIR)/$$test.img"; fi; \
		$(REFTRACE) -r -l $(BUILD_DIR)/emu/$$test.last $$args -o $(BUILD_DIR)/emu/$$test.out -b $(BUILD_DIR)/emu/$$test.bus $(BUILD_DIR)/$$test.bin \
		  > $(BUILD_DIR)/emu/$$test.trace 2> $(BUILD_DIR)/emu/$$test.log; \
		expected=$$?; \
		$(TRACE) -r -c $(TRACE_MAX_CLOCKS) $(3) $$args -o $(BUILD_DIR)/$(1)/$$test.out -b $(BUILD_DIR)/$(1)/$$test.bus $(BUILD_DIR)/$$test.bin \
		  > $(BUILD_DIR)/$(1)/$$test.trace 2> $(BUILD_DIR)/$(1)/$$test.log; \
		status=$$?; \
		if [ $$status -ne $$expected ]; then \
			tail -5 $(BUILD_DIR)/$(1)/$$test.log; \
			echo "FAILED: $$test (status $$status, the emulator ends with $$expected)"; \
			exit 1; \
		fi; \
		for kind in trace bus out; do \
			if ! cmp -s $(BUILD_DIR)/emu/$$test.$$kind $(BUILD_DIR)/$(1)/$$test.$$kind; then \
				echo "FAILED: $$test ($(BUILD_DIR)/$(1)/$$test.$$kind differs from $(BUILD_DIR)/emu/$$test.$$kind)"; \
				exit 1; \
			fi; \
		done; \
		if ! grep -v -e '^The RP2040 has sent' -e '^The debug port was' $(BUILD_DIR)/$(1)/$$test.log | cmp -s $(BUILD_DIR)/emu/$$test.log -; then \
			echo "FAILED: $$test ($(BUILD_DIR)/$(1)/$$test.log differs from $(BUILD_DIR)/emu/$$test.log)"; \
			exit 1; \
		fi; \
		$(4) \
		echo "passed: $$test$(5)"; \
	done
endef

.PHONY: suite
suite: build
	$(call RUN_TESTS,chip,$(TESTS),,,)

.PHONY: slow
slow: build
	$(call RUN_TESTS,slow,$(SLOW_TESTS),-w 500,, (a slow RP2040))

# A run that has repeated no transaction has tested nothing
.PHONY: faults
faults: build
	$(call RUN_TESTS,faults,$(FAULT_TESTS),-f $(FAULT_PERIOD),\
	  if ! grep -Eq '^The RP2040 has sent [1-9][0-9]* answers a second time$$' $(BUILD_DIR)/faults/$$test.log; then \
	    echo "FAILED: $$test (no transaction was repeated)"; exit 1; fi;, (answers held back))

# The debug port, read at its pins after every seventh instruction of every
# program of the suite and compared with the registers inside the chip, and
# after every 499th instruction of the kernel's session with its tests. A
# run that has read nothing has tested nothing. `cpu_dbg_lock` locks the
# port: from then on it must show nothing but that it is locked, and a run
# of that program that has read no locked port has tested nothing either.
#
# `cpu_icache` is left out: a read of the debug port empties the instruction
# cache, and that program checks which words the cache keeps.
#
# A read holds the CPU for about 8200 clocks: 12 for each of the 644 bits
# and the stop around them. The kernel's session takes 3520802767 clocks
# unread and 4402151031 with its 107598 reads, more than
# `TRACE_MAX_CLOCKS`, so its run has a limit of its own with a third to
# spare.
DEBUG_PERIOD=7
DEBUG_KERNEL_PERIOD=499
DEBUG_KERNEL_MAX_CLOCKS=6000000000
DEBUG_TESTS=$(filter-out cpu_icache,$(TESTS))

.PHONY: debug
debug: build $(if $(filter kernel,$(GROUPS)),kernel-input)
	$(call RUN_TESTS,debug,$(DEBUG_TESTS),-g $(DEBUG_PERIOD),\
	  if ! grep -Eq '^The debug port was read and compared [1-9][0-9]* times$$' $(BUILD_DIR)/debug/$$test.log; then \
	    echo "FAILED: $$test (the debug port was not read)"; exit 1; fi; \
	  if [ $$test = cpu_dbg_lock ] && ! grep -q '^The debug port was locked at' $(BUILD_DIR)/debug/$$test.log; then \
	    echo "FAILED: $$test (the locked debug port was not read)"; exit 1; fi;, (the debug port compared))
ifneq ($(filter kernel,$(GROUPS)),)
	@$(TRACE) -q -r -n $(PROGRAM_MAX_RETIRED) -c $(DEBUG_KERNEL_MAX_CLOCKS) -g $(DEBUG_KERNEL_PERIOD) -d $(KERNEL_DISK) -i $(TESTS_DIR)/kernel/tests.in \
	  -o $(BUILD_DIR)/debug/kernel_tests.out $(KERNEL) 2> $(BUILD_DIR)/debug/kernel_tests.log \
	  || { tail -5 $(BUILD_DIR)/debug/kernel_tests.log; echo "FAILED: kernel_tests (the debug port compared)"; exit 1; }
	@cmp -s $(TESTS_DIR)/kernel/tests.expect $(BUILD_DIR)/debug/kernel_tests.out \
	  || { echo "FAILED: kernel_tests (the console output differs while the debug port is read)"; exit 1; }
	@grep -Eq '^The debug port was read and compared [1-9][0-9]* times$$' $(BUILD_DIR)/debug/kernel_tests.log \
	  || { echo "FAILED: kernel_tests (the debug port was not read)"; exit 1; }
	@echo "passed: kernel_tests (the debug port compared: `sed -n 's/^The debug port was read and compared \([0-9]*\) times/\1/p' $(BUILD_DIR)/debug/kernel_tests.log` times)"
endif

# The safe start: the pin SAFE_N is low at the reset. Every program of the
# suite must run as on the emulator with its safe start, where every fetch
# carries its address and the cache keeps nothing, whatever the program
# writes to `cr0`: the requests on the bus are compared too. The debug port
# is read and must show the bit of the safe start. A run whose bus log has a
# fetch of "the next word" has tested nothing; `cpu_fetch_next` and
# `cpu_icache`, which check the very bytes that the safe start changes, are
# left out.
SAFE_TESTS=$(filter-out cpu_fetch_next mmu_fetch_next cpu_icache,$(TESTS))

# The safe start, the broken caches and the lock below run assembly tests
# only. A run without them (a job of the GitHub workflow whose `GROUPS`
# names no asm, which empties TESTS) skips these four targets; see the end
# of this part.
ifneq ($(TESTS),)

.PHONY: safe
safe: build
	@mkdir -p $(BUILD_DIR)/emu-safe $(BUILD_DIR)/safe
	@for test in $(SAFE_TESTS); do \
		args=""; \
		if [ -f ../asm/$$test.events ]; then args="$$args -e ../asm/$$test.events"; fi; \
		if [ -f ../asm/$$test.in ]; then args="$$args -i ../asm/$$test.in"; fi; \
		if [ -f ../asm/$$test.disk ]; then args="$$args -d $(BUILD_DIR)/$$test.img"; fi; \
		$(REFTRACE) -r -S -l $(BUILD_DIR)/emu-safe/$$test.last $$args -o $(BUILD_DIR)/emu-safe/$$test.out -b $(BUILD_DIR)/emu-safe/$$test.bus $(BUILD_DIR)/$$test.bin \
		  > $(BUILD_DIR)/emu-safe/$$test.trace 2> $(BUILD_DIR)/emu-safe/$$test.log; \
		expected=$$?; \
		$(TRACE) -r -S -c $(TRACE_MAX_CLOCKS) -g $(DEBUG_PERIOD) $$args -o $(BUILD_DIR)/safe/$$test.out -b $(BUILD_DIR)/safe/$$test.bus $(BUILD_DIR)/$$test.bin \
		  > $(BUILD_DIR)/safe/$$test.trace 2> $(BUILD_DIR)/safe/$$test.log; \
		status=$$?; \
		if [ $$status -ne $$expected ]; then \
			tail -5 $(BUILD_DIR)/safe/$$test.log; \
			echo "FAILED: $$test (the safe start: status $$status, the emulator ends with $$expected)"; \
			exit 1; \
		fi; \
		for kind in trace bus out; do \
			if ! cmp -s $(BUILD_DIR)/emu-safe/$$test.$$kind $(BUILD_DIR)/safe/$$test.$$kind; then \
				echo "FAILED: $$test ($(BUILD_DIR)/safe/$$test.$$kind differs from $(BUILD_DIR)/emu-safe/$$test.$$kind)"; \
				exit 1; \
			fi; \
		done; \
		if grep -q '^next,' $(BUILD_DIR)/safe/$$test.bus; then \
			echo "FAILED: $$test (a fetch without its address after the safe start)"; exit 1; fi; \
		if ! grep -Eq '^The debug port was read and compared [1-9][0-9]* times$$' $(BUILD_DIR)/safe/$$test.log; then \
			echo "FAILED: $$test (the debug port was not read)"; exit 1; fi; \
		echo "passed: $$test (the safe start)"; \
	done

# The safe start with a cache that has a fault: two broken copies of the
# cache, one that reports a hit for every address and one with every valid
# bit stuck high. With SAFE_N low the chip must run every program of the
# safe start as the emulator does, since it does not believe a cache that
# is off. Without the safe start such a chip runs nothing.
STUCK_SRCS=$(filter-out %/asc_icache.sv,$(CHIP_SRCS))
.PHONY: safe-fault
safe-fault: safe
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)/stuck1 $(BUILD_DIR)/stuck2
	sed -e 's/hit   = same && valid_q\[line\]\[word\] && (addr\[1:0\] == 2'"'"'b00);/hit   = 1'"'"'b1;/' $(CHIP_DIR)/src/asc_icache.sv > $(BUILD_DIR)/stuck1/asc_icache.sv
	grep -q "hit   = 1'b1;" $(BUILD_DIR)/stuck1/asc_icache.sv
	sed -e 's/hit   = same && valid_q\[line\]\[word\] && (addr\[1:0\] == 2'"'"'b00);/hit   = same \&\& (addr[1:0] == 2'"'"'b00);/' $(CHIP_DIR)/src/asc_icache.sv > $(BUILD_DIR)/stuck2/asc_icache.sv
	grep -q "hit   = same && (addr\[1:0\] == 2'b00);" $(BUILD_DIR)/stuck2/asc_icache.sv
	@for n in 1 2; do \
		$(VERILATOR) --cc --exe --build -j 4 -Wall -Wno-fatal +define+ASC_TEST_TICK --top-module asc_trace_top --prefix Vchip --Mdir $(BUILD_DIR)/stuck$$n/obj \
		  -CFLAGS "-std=c++17 -O2 -I$(abspath $(REFTRACE_DIR))" asc_trace_top.sv $(STUCK_SRCS) $(BUILD_DIR)/stuck$$n/asc_icache.sv asc_trace.cpp -o asc_trace \
		  > $(BUILD_DIR)/stuck$$n/build.log 2>&1 || { tail -20 $(BUILD_DIR)/stuck$$n/build.log; exit 1; }; \
		for test in $(SAFE_TESTS); do \
			args=""; \
			if [ -f ../asm/$$test.events ]; then args="$$args -e ../asm/$$test.events"; fi; \
			if [ -f ../asm/$$test.in ]; then args="$$args -i ../asm/$$test.in"; fi; \
			if [ -f ../asm/$$test.disk ]; then args="$$args -d $(BUILD_DIR)/$$test.img"; fi; \
			$(BUILD_DIR)/stuck$$n/obj/asc_trace -r -S -c $(TRACE_MAX_CLOCKS) $$args -o $(BUILD_DIR)/stuck$$n/$$test.out -b $(BUILD_DIR)/stuck$$n/$$test.bus $(BUILD_DIR)/$$test.bin \
			  > $(BUILD_DIR)/stuck$$n/$$test.trace 2> $(BUILD_DIR)/stuck$$n/$$test.log; \
			for kind in trace bus out; do \
				if ! cmp -s $(BUILD_DIR)/emu-safe/$$test.$$kind $(BUILD_DIR)/stuck$$n/$$test.$$kind; then \
					echo "FAILED: $$test (the safe start with broken cache $$n: $(BUILD_DIR)/stuck$$n/$$test.$$kind differs from $(BUILD_DIR)/emu-safe/$$test.$$kind)"; \
					exit 1; \
				fi; \
			done; \
		done; \
		echo "passed: the safe start with broken cache $$n (every program)"; \
	done

# The lock of the debug port, watched at the pin in every clock: the port
# shows a bit of `ip` that is 1 when `cpu_dbg_lock` locks it, and the pin
# must be low from the first clock of the lock on. A run that has seen no
# lock has tested nothing.
.PHONY: lock
lock: build $(BUILD_DIR)/cpu_dbg_lock.bin
	@mkdir -p $(BUILD_DIR)/lock
	@$(TRACE) -r -k -c $(TRACE_MAX_CLOCKS) -o $(BUILD_DIR)/lock/cpu_dbg_lock.out $(BUILD_DIR)/cpu_dbg_lock.bin \
	  > $(BUILD_DIR)/lock/cpu_dbg_lock.trace 2> $(BUILD_DIR)/lock/cpu_dbg_lock.log \
	  || { tail -5 $(BUILD_DIR)/lock/cpu_dbg_lock.log; echo "FAILED: cpu_dbg_lock (the pin of the debug port, watched)"; exit 1; }
	@grep -q '^The debug port was watched over 1 locks' $(BUILD_DIR)/lock/cpu_dbg_lock.log \
	  || { echo "FAILED: cpu_dbg_lock (the watch has seen no lock)"; exit 1; }
	@echo "passed: cpu_dbg_lock (the pin of the debug port goes low at once)"

# The lock with an interrupt request at its write. `cpu_dbg_lock_irq` opens
# the interrupt line of the RP2040, lets interrupts in and locks the port.
# The first run raises no request and tells the clock of the lock. Each
# further run holds the line high from one clock on: from each of the
# $(LOCK_IRQ_BEFORE) clocks before that clock and of the $(LOCK_IRQ_AFTER) after it. The line passes
# a filter of a few clocks and the write is one instruction of a few
# clocks, so the request comes up before the write, in each of its clocks,
# and after it. In every run the program must end well and the pin of the
# port must go low in the clock of the lock (`-k`). The request must have
# stood in the clock of the lock in some runs, been served before it in
# some, and come after it in some.
LOCK_IRQ_BEFORE=120
LOCK_IRQ_AFTER=16
.PHONY: lock-irq
lock-irq: build $(BUILD_DIR)/cpu_dbg_lock_irq.bin
	@mkdir -p $(BUILD_DIR)/lock
	@run() { \
		$(TRACE) -r -k -c $(TRACE_MAX_CLOCKS) $$1 -o $(BUILD_DIR)/lock/irq.out $(BUILD_DIR)/cpu_dbg_lock_irq.bin > $(BUILD_DIR)/lock/irq.trace 2> $(BUILD_DIR)/lock/irq.log \
		  || { tail -5 $(BUILD_DIR)/lock/irq.log; echo "FAILED: cpu_dbg_lock_irq $$1"; exit 1; }; \
		tail -1 $(BUILD_DIR)/lock/irq.trace | cut -d, -f4 | grep -q '^0000600d$$' \
		  || { echo "FAILED: cpu_dbg_lock_irq $$1 (the program ended with `tail -1 $(BUILD_DIR)/lock/irq.trace | cut -d, -f4` in r0)"; exit 1; }; \
		grep -q '^The debug port was watched over 1 locks' $(BUILD_DIR)/lock/irq.log \
		  || { echo "FAILED: cpu_dbg_lock_irq $$1 (the watch has seen no lock)"; exit 1; }; \
		got=`sed -n 's/^The debug port was locked in clock //p' $(BUILD_DIR)/lock/irq.log`; \
		served=`tail -1 $(BUILD_DIR)/lock/irq.trace | cut -d, -f10`; \
	}; \
	run ""; at=$$got; \
	test "$$served" = 00000000 || { echo "FAILED: cpu_dbg_lock_irq (an interrupt with no request)"; exit 1; }; \
	before=0; standing=0; after=0; \
	for c in `seq $$((at - $(LOCK_IRQ_BEFORE))) $$((at + $(LOCK_IRQ_AFTER)))`; do \
		run "-I $$c"; \
		test "$$served" = 00000001 || { echo "FAILED: cpu_dbg_lock_irq -I $$c (the request was served $$served times)"; exit 1; }; \
		if [ $$got -gt $$at ]; then before=$$((before + 1)); \
		elif [ $$got -ne $$at ]; then echo "FAILED: cpu_dbg_lock_irq -I $$c (the lock came early, in clock $$got)"; exit 1; \
		elif [ $$c -le $$at ]; then standing=$$((standing + 1)); \
		else after=$$((after + 1)); fi; \
	done; \
	test $$before -gt 0 -a $$standing -gt 4 -a $$after -gt 0 \
	  || { echo "FAILED: cpu_dbg_lock_irq (the runs miss a case: $$before before, $$standing at, $$after after the lock)"; exit 1; }; \
	echo "passed: cpu_dbg_lock_irq (the request served before the lock in $$before runs, raised by the clock of the lock and served after it in $$standing, raised later in $$after; lock in clock $$at)"

else

.PHONY: safe safe-fault lock lock-irq
safe safe-fault lock lock-irq:
	@echo "skipped: $@ (no assembly tests in this run)"

endif

# Runs the program `$$image` with the options `$$args` on the emulator
# `$(1)` and on the chip `$(2)`, step by step, under the name `$$name`, with
# their outputs in `$(3)` and `$(4)` of the build directory. The lines of CPU state
# of a long program are not kept: the two runs must print lines with the same
# checksum. The requests on the bus are compared, counted in `$$name.trans`
# of `$(4)`, and then removed, because they take a gigabyte or more. A run with
# a disk must leave the same disk on both sides. The texts of `-u` and `-p`,
# which may hold spaces, are `$$until` and `$$prompt` when they are set, and
# `$$clocks`, when it is set, is the chip's limit of clocks for `-c` in
# place of `$(TRACE_MAX_CLOCKS)`. When `$$disk` is set, each side boots its
# own disk of that name in its output directory, such as one that an earlier
# run saved there. A run passes with status 0 or with one of the statuses of
# `$$passes`. Every word of `$$args` that is not an option names a file, and
# a missing file, or a run of either side that does not pass, fails before
# the two sides are compared.
define RUN_IN_STEP
	for file in $(1) $(2) $$image $$args; do \
		case $$file in -*) continue;; esac; \
		if [ ! -f $$file ]; then echo "FAILED: $$name (no file $$file)"; exit 1; fi; \
	done; \
	for side in $(3) $(4); do \
		if [ $$side = $(3) ]; then tool=$(1); limit=; else tool=$(2); limit="-c $${clocks:-$(TRACE_MAX_CLOCKS)}"; fi; \
		rm -f $(BUILD_DIR)/$$side/$$name.img; \
		{ $$tool -r -n $(PROGRAM_MAX_RETIRED) $$limit $$args $${disk:+-d $(BUILD_DIR)/$$side/$$disk} $${until:+-u "$$until"} $${prompt:+-p "$$prompt"} \
		    -s $(BUILD_DIR)/$$side/$$name.img \
		    -o $(BUILD_DIR)/$$side/$$name.out -b $(BUILD_DIR)/$$side/$$name.bus $$image \
		    2> $(BUILD_DIR)/$$side/$$name.log; echo $$? > $(BUILD_DIR)/$$side/$$name.status; } \
		  | cksum > $(BUILD_DIR)/$$side/$$name.sum; \
	done; \
	for side in $(3) $(4); do \
		case " 0 $$passes " in \
			*" `cat $(BUILD_DIR)/$$side/$$name.status` "*) ;; \
			*) cat $(BUILD_DIR)/$$side/$$name.log; \
			   echo "FAILED: $$name (status `cat $(BUILD_DIR)/$$side/$$name.status` on $$side)"; \
			   exit 1;; \
		esac; \
	done; \
	kinds="status sum bus out log"; \
	if [ -f $(BUILD_DIR)/$(3)/$$name.img ]; then kinds="$$kinds img"; fi; \
	for kind in $$kinds; do \
		if ! cmp -s $(BUILD_DIR)/$(3)/$$name.$$kind $(BUILD_DIR)/$(4)/$$name.$$kind; then \
			echo "FAILED: $$name ($(BUILD_DIR)/$(4)/$$name.$$kind differs from $(BUILD_DIR)/$(3)/$$name.$$kind)"; \
			exit 1; \
		fi; \
	done; \
	echo $$((`wc -l < $(BUILD_DIR)/$(4)/$$name.bus` - 1)) > $(BUILD_DIR)/$(4)/$$name.trans; \
	rm -f $(BUILD_DIR)/$(3)/$$name.bus $(BUILD_DIR)/$(4)/$$name.bus; \
	echo "passed: $$name"
endef

.PHONY: programs
programs: build inputs
	@mkdir -p $(BUILD_DIR)/emu $(BUILD_DIR)/chip
	@for image in $(PROGRAMS); do \
		name=`basename $$image .bin`; \
		args=""; \
		$(call RUN_IN_STEP,$(REFTRACE),$(TRACE),emu,chip); \
	done
	@for session in $(KERNEL_SESSIONS); do \
		name=kernel_$$session; \
		image=$(KERNEL); \
		args="-d $(KERNEL_DISK) -i $(TESTS_DIR)/kernel/$$session.in"; \
		$(call RUN_IN_STEP,$(REFTRACE),$(TRACE),emu,chip); \
	done

# The kernel's sessions and `ram.s` of the reference on the chip behind a
# bridge with 8 MB of RAM, compared step by step with `asc_reftrace_8m`.
# `ram.s` must find 8 MB and reach their last word.
RAM_TEST=$(REFTRACE_DIR)/ram.s

.PHONY: kernel-8m
kernel-8m: $(TRACE_8M) $(REFTRACE_8M) $(ASA) kernel-input
	@mkdir -p $(BUILD_DIR)/emu-8m $(BUILD_DIR)/chip-8m
	@$(ASA) $(RAM_TEST) $(BUILD_DIR)/ram.bin > /dev/null
	@name=ram; image=$(BUILD_DIR)/ram.bin; args=""; \
	$(call RUN_IN_STEP,$(REFTRACE_8M),$(TRACE_8M),emu-8m,chip-8m); \
	if [ "`cat $(BUILD_DIR)/chip-8m/ram.out`" != "ram 00800000" ]; then \
		echo "FAILED: ram (the chip with 8 MB prints '`cat $(BUILD_DIR)/chip-8m/ram.out`')"; exit 1; fi
	@for session in $(KERNEL_SESSIONS); do \
		name=kernel_$$session; \
		image=$(KERNEL); \
		args="-d $(KERNEL_DISK) -i $(TESTS_DIR)/kernel/$$session.in"; \
		$(call RUN_IN_STEP,$(REFTRACE_8M),$(TRACE_8M),emu-8m,chip-8m); \
	done

# The chip on the Tang Nano 20K with the board's RAM server and SDRAM:
# `make machine` (`machine/machine.mk`)
include machine/machine.mk

# Linux of `../linux/` on the chip behind a bridge with 8 MB of RAM,
# compared step by step with `asc_reftrace_8m`. The boot ends at the shell's
# first prompt and prints its transactions on the bus and the seconds they
# take at `BUS_RATE` a second, the rate of the real chip with an RP2040. The
# session types the lines of `session.in` at the prompts and ends parked with
# status 0 or 1, as in `../linux/`.
LINUX_LOADER=../../asc2-linux/boot/build/loader.bin
LINUX_DISK=$(TESTS_DIR)/linux/build/disk.img
BUS_RATE=110000

.PHONY: linux-8m
linux-8m: $(TRACE_8M) $(REFTRACE_8M)
	@$(MAKE) -C $(TESTS_DIR) linux-suite > $(BUILD_DIR)/linux.log 2>&1 || { tail -20 $(BUILD_DIR)/linux.log; exit 1; }
	@mkdir -p $(BUILD_DIR)/emu-8m $(BUILD_DIR)/chip-8m
	@name=linux_boot; image=$(LINUX_LOADER); args="-d $(LINUX_DISK)"; until='# '; \
	$(call RUN_IN_STEP,$(REFTRACE_8M),$(TRACE_8M),emu-8m,chip-8m); \
	trans=`cat $(BUILD_DIR)/chip-8m/linux_boot.trans`; \
	echo "linux_boot: $$trans transactions on the bus, `echo "scale=1; $$trans / $(BUS_RATE)" | bc` s at $(BUS_RATE) a second"
	@name=linux_session; image=$(LINUX_LOADER); args="-d $(LINUX_DISK) -i $(TESTS_DIR)/linux/session.in"; \
	prompt='# '; passes=1; \
	$(call RUN_IN_STEP,$(REFTRACE_8M),$(TRACE_8M),emu-8m,chip-8m)

# The chip on its own time, as on a board: no STOP between the
# instructions, and a timer that steps once in 256 clocks. Interrupts come at
# other moments than in the emulator, so a program must end the same way and
# print the same on the console, and nothing else is compared. The
# emulator's last instructions go to `$$name.last`, as in `RUN_TESTS`.
define RUN_ON_OWN_TIME
	$(REFTRACE) -q -r -n $(PROGRAM_MAX_RETIRED) -l $(BUILD_DIR)/emu/$$name.last $$args -o $(BUILD_DIR)/emu/$$name.out $$image 2> $(BUILD_DIR)/emu/$$name.log; \
	expected=$$?; \
	$(TRACE) -t -r -n $(PROGRAM_MAX_RETIRED) -c $(TRACE_MAX_CLOCKS) $$args -o $(BUILD_DIR)/own-time/$$name.out $$image 2> $(BUILD_DIR)/own-time/$$name.log; \
	status=$$?; \
	if [ $$status -ne $$expected ]; then \
		tail -5 $(BUILD_DIR)/own-time/$$name.log; \
		echo "FAILED: $$name (status $$status, the emulator ends with $$expected)"; \
		exit 1; \
	fi; \
	for kind in out log; do \
		if ! cmp -s $(BUILD_DIR)/emu/$$name.$$kind $(BUILD_DIR)/own-time/$$name.$$kind; then \
			echo "FAILED: $$name ($(BUILD_DIR)/own-time/$$name.$$kind differs from $(BUILD_DIR)/emu/$$name.$$kind)"; \
			exit 1; \
		fi; \
	done; \
	echo "passed: $$name (on the chip's own time)"
endef

.PHONY: own-time
own-time: build inputs
	@mkdir -p $(BUILD_DIR)/emu $(BUILD_DIR)/own-time
	@for image in $(addprefix $(BUILD_DIR)/,$(addsuffix .bin,$(TESTS))) $(PROGRAMS); do \
		name=`basename $$image .bin`; \
		args=""; \
		if [ -f ../asm/$$name.events ]; then args="$$args -e ../asm/$$name.events"; fi; \
		if [ -f ../asm/$$name.in ]; then args="$$args -i ../asm/$$name.in"; fi; \
		if [ -f ../asm/$$name.disk ]; then args="$$args -d $(BUILD_DIR)/$$name.img"; fi; \
		$(RUN_ON_OWN_TIME); \
	done
	@for session in $(KERNEL_SESSIONS); do \
		name=kernel_$$session; \
		image=$(KERNEL); \
		args="-d $(KERNEL_DISK) -i $(TESTS_DIR)/kernel/$$session.in"; \
		$(RUN_ON_OWN_TIME); \
	done

# Builds the programs of the chip's cocotb test anew, as that test keeps
# them: the images, and the files of the same name that the test reads.
.PHONY: cocotb-images
cocotb-images: $(ASA)
	@rm -rf "$(COCOTB_BUILD_DIR)"
	@mkdir -p $(COCOTB_BUILD_DIR)
	@for test in $(COCOTB_TESTS); do \
		$(ASA) ../asm/$$test.s $(COCOTB_BUILD_DIR)/$$test.bin || exit 1; \
		for kind in bus stop events; do \
			if [ -f ../asm/$$test.$$kind ]; then cp ../asm/$$test.$$kind $(COCOTB_BUILD_DIR)/ || exit 1; fi; \
		done; \
	done

# The copies in the chip's repository must be the files that were just
# built: none other, none missing, and none left over.
.PHONY: cocotb-check
cocotb-check: cocotb-images
	$(CHIP_CHECK)
	@diff -r $(COCOTB_BUILD_DIR) $(COCOTB_DIR) \
	  || { echo "FAILED: $(COCOTB_DIR) differs from the programs built here; \`make cocotb-copy\` writes them anew"; exit 1; }
	@echo "passed: the programs of the chip's cocotb test are the ones built here"

# Writes the copies. Run the cocotb test of the chip after it.
.PHONY: cocotb-copy
cocotb-copy: cocotb-images
	$(CHIP_CHECK)
	@rm -rf "$(COCOTB_DIR)"
	@cp -r $(COCOTB_BUILD_DIR) $(COCOTB_DIR)
	@echo "copied: `ls $(COCOTB_DIR) | wc -l` files to $(COCOTB_DIR)"

# Prints the clocks that the jobs of `../gain/gain.py` take on the chip, for
# an RP2040 that answers at once and for one that answers as the bridge of
# the bench does (`../gain/gain_time.py`). It is not a test, but every value
# that a job stores is compared with a model in Python.
.PHONY: gain
gain: $(TRACE) $(REFTRACE) $(ASA)
	python3 -I ../gain/gain_time.py clocks $(ASA) $(REFTRACE) $(TRACE) $(BUILD_DIR)/gain

.PHONY: clean
clean:
	rm -rf "$(BUILD_DIR)"

# Further runs, each in a file of its own beside this one,
# included last so that `all` stays the first target.
-include $(wildcard *.mk)

# A removal above puts BUILD_DIR before a "/": an empty one would make it a path from
# the root, and a space would split it, so each must be one word with no space around it
ifneq ($(words $(BUILD_DIR)),1)
$(error BUILD_DIR is empty or has a space, which a removal would turn into a path from the root or split: nothing was done)
endif
ifneq "$(BUILD_DIR)" "$(strip $(BUILD_DIR))"
$(error BUILD_DIR has a space around it, which a removal would split: nothing was done)
endif

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
