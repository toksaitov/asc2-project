# Linux with the MMU of `../linux-mmu/` on the chip behind a bridge with
# 8 MB of RAM, compared step by step with `asc_reftrace_8m`: the state of
# each instruction, the console, the requests on the bus and the disk, as
# `RUN_IN_STEP` compares them.
#
# * `linux_mmu_boot`: the run ends at the shell's first prompt. It prints the
#   instructions up to there, its transactions on the bus and the seconds
#   they take at `BUS_RATE` a second.
# * `linux_mmu_session`: the lines of `linux-mmu/chip-session.in` are typed
#   at the prompts. The shell prints the kernel's version, lists the root,
#   runs `/mnt/process` of `../linux-mmu/` and powers the machine off, which
#   halts it: the port has no power to switch off. The run ends at the
#   kernel's line of the halt and prints its instructions and transactions.
#
# `make linux-mmu-8m-long` runs the two sessions of `../linux-mmu/` instead,
# in this order:
#
# * `linux_mmu_session1`: the lines of `session1.in` are typed at the
#   prompts; the last reboots the machine. The run ends at the kernel's line
#   of the reboot, and each side saves its disk as the run leaves it.
# * `linux_mmu_session2`: each side boots the disk that it saved and types
#   `session2.in`, which reads back the file of the first session and halts
#   the machine.
#
# Each prints its instructions, its transactions on the bus and the seconds
# that its runs in step took. The first session takes about 298 million
# instructions and 22 billion clocks of the chip, more than the 100 million
# and the 4 billion that the other runs have, so the two sessions run with
# about twice that. They take about two hours in all, and the bus logs of
# the first, about 30 bytes a transaction, take several gigabytes on each
# side until they are compared and removed. The target is no part of `make`.
#
# The console of each session from the first prompt on must be the lines of
# its `.expect` file, masked as in `../linux-mmu/` and with the names of
# weekdays written D, and the kernel must report no fault of its own. The
# instructions are counted by a run of `asc_reftrace_8m` alone; the runs in
# step print the same count on both sides or fail. The disk is made by
# `../linux-mmu/` in a new directory of `build/tmp` here, which goes however
# the runs end; the long sessions keep their outputs and saved disks there
# too. The two short runs take about half an hour in all, the session
# about two thirds of it.

LINUX_MMU_DIR=$(TESTS_DIR)/linux-mmu
LINUX_MMU_TMP_ROOT=$(abspath $(BUILD_DIR)/tmp)
# The directory of the disk, which `LINUX_MMU_SCRATCH` below gives
LINUX_MMU_TMP=
LINUX_MMU_DISK=$(LINUX_MMU_TMP)/disk.img
# The shell's prompt, "# " of `/etc/profile`
LINUX_MMU_EMPTY=
LINUX_MMU_PROMPT=\# $(LINUX_MMU_EMPTY)
LINUX_MMU_HALT=reboot: Power off not available: System halted instead
# The chip's limit of clocks for the session, which takes about 4.8 billion,
# more than the 4 billion that `asc_trace` gives a run by default
LINUX_MMU_CLOCKS=10000000000
# The directory of the long sessions' files, the kernel's lines that end
# them and their limits of instructions and of the chip's clocks
LINUX_MMU_LONG_DIR=$(LINUX_MMU_DIR)
LINUX_MMU_REBOOT=reboot: Restarting system
LINUX_MMU_HALTED=reboot: System halted
LINUX_MMU_LONG_RETIRED=600000000
LINUX_MMU_LONG_CLOCKS=40000000000
LINUX_MMU_BAD=Bad page|BUG|Oops|Unable to handle|Kernel panic
LINUX_MMU_MASK=sed -e '/^= /b' -e 's/[0-9][0-9]*/N/g' -e 's/  */ /g' \
	-e 's/ [JFMASOND][a-z][a-z] N / M N /' -e 's/ [MTWFS][a-z][a-z] M / D M /'

# LINUX_MMU_SCRATCH GOALS: makes GOALS in a make of its own with
# `LINUX_MMU_TMP` a new directory of `LINUX_MMU_TMP_ROOT`, which goes
# whether the make passes, fails or is stopped.
define LINUX_MMU_SCRATCH
	@mkdir -p $(LINUX_MMU_TMP_ROOT); \
	tmp=$$(mktemp -d $(LINUX_MMU_TMP_ROOT)/linux-mmu-8m.XXXXXX) || exit 1; \
	trap 'rm -rf "$$tmp"' EXIT; trap 'exit 1' HUP INT TERM; \
	$(MAKE) --no-print-directory LINUX_MMU_TMP=$$tmp $(1)
endef

# LINUX_MMU_DISK_MAKE: makes the disk of `../linux-mmu/` in `LINUX_MMU_TMP`
# and the directories of the outputs. The make of `../linux-mmu/` has its own
# `BUILD_DIR`: a variable on the command line of a make goes to every make
# under it, and `BUILD_DIR` there would move the loader of
# `../../asc2-linux/boot/` away from `LINUX_LOADER`. `TMP` goes down as it
# does from the targets of `../linux-mmu/` themselves.
define LINUX_MMU_DISK_MAKE
	$(if $(LINUX_MMU_TMP),,$(error Invalid LINUX_MMU_TMP: make linux-mmu-8m or linux-mmu-8m-long))
	@mkdir -p $(BUILD_DIR)/emu-8m $(BUILD_DIR)/chip-8m
	@$(MAKE) -C $(LINUX_MMU_DIR) TMP=$(LINUX_MMU_TMP) $(LINUX_MMU_DISK) > $(BUILD_DIR)/linux-mmu.log 2>&1 || \
	  { tail -20 $(BUILD_DIR)/linux-mmu.log; exit 1; }
endef

# LINUX_MMU_COUNT UNTIL DISK [OPTIONS]: prints the instructions of the
# emulator up to the text UNTIL on the console of the machine booted from
# DISK, with the RAM of the runs in step.
define LINUX_MMU_COUNT
`$(REFTRACE_8M) -r -q -n $(PROGRAM_MAX_RETIRED) -u "$(1)" $(3) -d $(2) \
	  -o /dev/null $(LINUX_LOADER) | sed -n 's/^retired //p'`
endef

# LINUX_MMU_CONSOLE EXPECT: fails unless the chip's console of the run
# `$$name` reports no fault of the kernel's and, masked, is the lines of
# EXPECT.
define LINUX_MMU_CONSOLE
out=$(BUILD_DIR)/chip-8m/$$name.out; \
	if grep -E -q '$(LINUX_MMU_BAD)' $$out; then \
		echo "FAILED: $$name (the kernel has reported a fault of its own)"; exit 1; \
	fi; \
	{ tr -d '\r' < $$out; echo; } | sed -n '/^# /,$$p' | $(LINUX_MMU_MASK) > $(BUILD_DIR)/chip-8m/$$name.lines; \
	if ! diff -u $(1) $(BUILD_DIR)/chip-8m/$$name.lines; then \
		echo "FAILED: $$name (the console output differs)"; exit 1; \
	fi
endef

.PHONY: linux-mmu-8m
linux-mmu-8m: $(TRACE_8M) $(REFTRACE_8M)
	$(call LINUX_MMU_SCRATCH,linux-mmu-8m-runs)

.PHONY: linux-mmu-8m-runs
linux-mmu-8m-runs:
	$(LINUX_MMU_DISK_MAKE)
	@name=linux_mmu_boot; image=$(LINUX_LOADER); args="-d $(LINUX_MMU_DISK)"; until='$(LINUX_MMU_PROMPT)'; \
	$(call RUN_IN_STEP,$(REFTRACE_8M),$(TRACE_8M),emu-8m,chip-8m); \
	retired=$(call LINUX_MMU_COUNT,$(LINUX_MMU_PROMPT),$(LINUX_MMU_DISK)); \
	trans=`cat $(BUILD_DIR)/chip-8m/$$name.trans`; \
	echo "$$name: $$retired instructions, $$trans transactions on the bus, `echo "scale=1; $$trans / $(BUS_RATE)" | bc` s at $(BUS_RATE) a second"
	@name=linux_mmu_session; image=$(LINUX_LOADER); \
	args="-d $(LINUX_MMU_DISK) -i linux-mmu/chip-session.in"; prompt='$(LINUX_MMU_PROMPT)'; until='$(LINUX_MMU_HALT)'; clocks=$(LINUX_MMU_CLOCKS); \
	$(call RUN_IN_STEP,$(REFTRACE_8M),$(TRACE_8M),emu-8m,chip-8m); \
	$(call LINUX_MMU_CONSOLE,linux-mmu/chip-session.expect); \
	retired=$(call LINUX_MMU_COUNT,$(LINUX_MMU_HALT),$(LINUX_MMU_DISK),-p "$(LINUX_MMU_PROMPT)" -i linux-mmu/chip-session.in); \
	echo "$$name: $$retired instructions, `cat $(BUILD_DIR)/chip-8m/$$name.trans` transactions on the bus"

# The long sessions keep their outputs and saved disks in `LINUX_MMU_OUT`,
# the scratch directory, as their `BUILD_DIR`, so that they go with it. It is
# not given as `BUILD_DIR` on the command line, which would go down to the
# make of the loader as above.
.PHONY: linux-mmu-8m-long
linux-mmu-8m-long: $(TRACE_8M) $(REFTRACE_8M)
	$(call LINUX_MMU_SCRATCH,LINUX_MMU_OUT=$$tmp TRACE_8M=$(abspath $(TRACE_8M)) \
	  PROGRAM_MAX_RETIRED=$(LINUX_MMU_LONG_RETIRED) linux-mmu-8m-long-runs)

ifneq ($(LINUX_MMU_OUT),)
BUILD_DIR=$(LINUX_MMU_OUT)
endif

.PHONY: linux-mmu-8m-long-runs
linux-mmu-8m-long-runs:
	$(LINUX_MMU_DISK_MAKE)
	@name=linux_mmu_session1; image=$(LINUX_LOADER); start=`date +%s`; \
	args="-d $(LINUX_MMU_DISK) -i $(LINUX_MMU_LONG_DIR)/session1.in"; prompt='$(LINUX_MMU_PROMPT)'; \
	until='$(LINUX_MMU_REBOOT)'; clocks=$(LINUX_MMU_LONG_CLOCKS); \
	$(call RUN_IN_STEP,$(REFTRACE_8M),$(TRACE_8M),emu-8m,chip-8m); \
	seconds=$$((`date +%s` - start)); \
	$(call LINUX_MMU_CONSOLE,$(LINUX_MMU_LONG_DIR)/session1.expect); \
	retired=$(call LINUX_MMU_COUNT,$(LINUX_MMU_REBOOT),$(LINUX_MMU_DISK),-p "$(LINUX_MMU_PROMPT)" -i $(LINUX_MMU_LONG_DIR)/session1.in); \
	echo "$$name: $$retired instructions, `cat $(BUILD_DIR)/chip-8m/$$name.trans` transactions on the bus, $$seconds s"
	@name=linux_mmu_session2; image=$(LINUX_LOADER); start=`date +%s`; disk=linux_mmu_session1.img; \
	args="-i $(LINUX_MMU_LONG_DIR)/session2.in"; prompt='$(LINUX_MMU_PROMPT)'; \
	until='$(LINUX_MMU_HALTED)'; clocks=$(LINUX_MMU_LONG_CLOCKS); \
	$(call RUN_IN_STEP,$(REFTRACE_8M),$(TRACE_8M),emu-8m,chip-8m); \
	seconds=$$((`date +%s` - start)); \
	$(call LINUX_MMU_CONSOLE,$(LINUX_MMU_LONG_DIR)/session2.expect); \
	retired=$(call LINUX_MMU_COUNT,$(LINUX_MMU_HALTED),$(BUILD_DIR)/emu-8m/$$disk,-p "$(LINUX_MMU_PROMPT)" -i $(LINUX_MMU_LONG_DIR)/session2.in); \
	echo "$$name: $$retired instructions, `cat $(BUILD_DIR)/chip-8m/$$name.trans` transactions on the bus, $$seconds s"
