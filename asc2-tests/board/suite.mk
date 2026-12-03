# The board recipes run under board/run.py, which owns the bench and saves its disk.
include Makefile

.NOTPARALLEL:
BRIDGE_KEPT=$(BRIDGE) --board-file "$$ASC2_BOARD_RUN/board.id"
SESSION_KEPT=$(SESSION) --board-file "$$ASC2_BOARD_RUN/board.id"

.PHONY: board-ready
board-ready:
	@python3 -I board/run.py --check

# Reads the disk of the Pico into `$(1).img` and checks its file system. The
# disk must have the files of the disk $(2), which the same session has left
# on the emulator.
define CHECK_BOARD_DISK
	$(BRIDGE_KEPT) disk get $(BOARD_BUILD_DIR)/$(1).img || exit 1; \
	if ! $(KRFFS) check $(BOARD_BUILD_DIR)/$(1).img > $(BOARD_BUILD_DIR)/$(1).check 2>&1; then \
		tail -5 $(BOARD_BUILD_DIR)/$(1).check; \
		echo "FAILED: kernel/$(1) on the board (the file system of $(BOARD_BUILD_DIR)/$(1).img is broken)"; \
		exit 1; \
	fi; \
	$(KRFFS) list $(BOARD_BUILD_DIR)/$(1).img > $(BOARD_BUILD_DIR)/$(1).list || exit 1; \
	$(KRFFS) list $(2) > $(BOARD_BUILD_DIR)/$(1).emu.list || exit 1; \
	$(call COMPARE,$(1) on the board,$(BOARD_BUILD_DIR)/$(1).emu.list,$(BOARD_BUILD_DIR)/$(1).list,the disk has other files than on the emulator)
endef

# The C programs and the kernel on the board: the chip in an FPGA board and
# the Pico with the firmware of `../asc2-bridge/`. Each program must print
# on the board what it prints on the emulator. Two programs come first: the
# smoke program, and `board/disk.s`, which writes a sector of the Pico's
# flash and reads it back. The kernel runs its three sessions with the disk
# in the flash of the Pico, and the disk is read back and checked. One C
# program also runs its first instructions one at a time, each compared with
# the emulator's, and is stopped and let go in the middle of its run. With
# `BOARD_RAM=8M`, for the 8 MB build, the kernel's lines come from
# `board-tang` and every other line stays as it is. This
# target is not a part of `make`: it needs the two boards on the table, and
# `picotool` for the disk.
.PHONY: board-suite
board-suite: board-ready long-suite c-suite kernel-suite $(BOARD_KERNEL) board-keys board-lock board-regs board-button board-screen
	@mkdir -p $(BOARD_BUILD_DIR)
	@$(ASA) ../asc2-firmware/hello.s $(BOARD_BUILD_DIR)/hello.bin
	@$(BRIDGE_KEPT) check $(BOARD_BUILD_DIR)/hello.bin board/hello.expect
	@$(ASA) board/disk.s $(BOARD_BUILD_DIR)/disk.bin
	@$(BRIDGE_KEPT) check $(BOARD_BUILD_DIR)/disk.bin board/disk.expect
	@$(ASA) board/dot4.s $(BOARD_BUILD_DIR)/dot4.bin
	@if ! $(REFTRACE) $(REFTRACE_FLAGS) -o $(BOARD_BUILD_DIR)/dot4.out $(BOARD_BUILD_DIR)/dot4.bin \
	      2> $(BOARD_BUILD_DIR)/dot4.log || ! cmp -s board/dot4.expect $(BOARD_BUILD_DIR)/dot4.out; then \
		cat $(BOARD_BUILD_DIR)/dot4.log; \
		echo "FAILED: board/dot4 on the emulator"; \
		exit 1; \
	fi
	@$(BRIDGE_KEPT) check $(BOARD_BUILD_DIR)/dot4.bin board/dot4.expect
	@$(ASA) board/high.s $(BOARD_BUILD_DIR)/high.bin
	@if ! $(REFTRACE) $(REFTRACE_FLAGS) -o $(BOARD_BUILD_DIR)/high.out $(BOARD_BUILD_DIR)/high.bin \
	      2> $(BOARD_BUILD_DIR)/high.log || ! cmp -s board/high.expect $(BOARD_BUILD_DIR)/high.out; then \
		cat $(BOARD_BUILD_DIR)/high.log; \
		echo "FAILED: board/high on the emulator"; \
		exit 1; \
	fi
	@$(BRIDGE_KEPT) check $(BOARD_BUILD_DIR)/high.bin board/high.expect
	@for test in $(LONG_TESTS); do \
		$(BRIDGE_KEPT) check $(LONG_BUILD_DIR)/$$test.bin long/$$test.expect || exit 1; \
	done
	@for test in $(C_TESTS); do \
		$(BRIDGE_KEPT) check $(C_BUILD_DIR)/$$test.bin $(C_BUILD_DIR)/$$test.expect || exit 1; \
	done
	@$(REFTRACE) -n $(BOARD_STEPS) $(C_BUILD_DIR)/$(BOARD_STEPS_TEST).bin > $(BOARD_BUILD_DIR)/steps.trace 2> /dev/null; \
	$(BRIDGE_KEPT) check $(C_BUILD_DIR)/$(BOARD_STEPS_TEST).bin $(C_BUILD_DIR)/$(BOARD_STEPS_TEST).expect \
	  --steps $(BOARD_BUILD_DIR)/steps.trace
	@$(MAKE) --no-print-directory -f board/suite.mk board-kernel

# The kernel on the board, the part of `board-suite` that `board-tang-8m`
# runs too: the three sessions with the disk in the flash of the Pico, the
# disk read back and checked after `again` and `tests`, and `kernel/screen`.
# The lines come from `kernel-suite`, or with `BOARD_RAM=8M` from
# `board-tang`, which must have run.
.PHONY: board-kernel
board-kernel: board-ready
	@mkdir -p $(BOARD_BUILD_DIR)
	@$(BRIDGE_KEPT) disk put $(KERNEL_DISK)
	@$(BRIDGE_KEPT) check $(KERNEL) $(BOARD_SHELL_EXPECT) --input kernel/shell.in --for $(BOARD_KERNEL_SECONDS)
	@$(BRIDGE_KEPT) check $(KERNEL) $(BOARD_KERNEL_DIR)/again.out --input kernel/again.in --for $(BOARD_KERNEL_SECONDS)
	@$(call CHECK_BOARD_DISK,again,$(BOARD_KERNEL_DIR)/again.img); \
	$(KRFFS) get $(BOARD_BUILD_DIR)/again.img copy $(BOARD_BUILD_DIR)/again.copy || exit 1; \
	$(call COMPARE,again on the board,$(RACH2_BUILD_DIR)/bin/ish,$(BOARD_BUILD_DIR)/again.copy,the copy of a file differs from the file); \
	echo "passed: the disk after kernel/again on the board"
	@$(BRIDGE_KEPT) disk put $(KERNEL_DISK)
	@$(BRIDGE_KEPT) check $(KERNEL) $(BOARD_TESTS_EXPECT) --input kernel/tests.in --for $(BOARD_KERNEL_SECONDS)
	@$(call CHECK_BOARD_DISK,tests,$(BOARD_KERNEL_DIR)/tests.img); \
	echo "passed: the disk after kernel/tests on the board"
	@$(BRIDGE_KEPT) check $(KERNEL) $(BOARD_SCREEN_EXPECT) --input kernel/screen.in --for $(BOARD_KERNEL_SECONDS) \
	  --press "$(BOARD_SCREEN_PRESSES)" --frame $(BOARD_SCREEN_FRAME)

# The lines of `kernel/showcase` and `kernel/tour` in the file $(1) that
# are the same on the board and on the emulator: the start up to the first
# prompt, the commands, the first line of each program and of each card of
# the tour, the end of the tour, and the end of the session with the counts
# of the kernel's pages taken out. The other lines give results and speeds,
# which depend on the clock and on when a press comes.
define SHOWCASE_LINES
tr -d '\r' < $(1) | sed -n -E -e '1,/^\$$ /{p;d;}' \
	  -e '/^\$$ |^[a-z]+: |^tour [0-9]+ of [0-9]+: |^The tour showed /p' -e '/^The first process has ended/,$$p' | \
	  sed -E '/^No processes are left:/s/[0-9]+/N/g'
endef

# Fails unless the console of `kernel/$(1)` on the board shows the lines of
# `SHOWCASE_LINES` that it shows on the emulator.
define BOARD_SHOWCASE_CHECK
	$(call SHOWCASE_LINES,$(BOARD_8M_DIR)/$(1).out) > $(BOARD_8M_DIR)/$(1).lines; \
	$(call SHOWCASE_LINES,$(BOARD_8M_DIR)/$(1).board) > $(BOARD_8M_DIR)/$(1).board.lines; \
	if ! diff -u $(BOARD_8M_DIR)/$(1).lines $(BOARD_8M_DIR)/$(1).board.lines; then \
		echo "FAILED: kernel/$(1) on the board (the console output differs)"; exit 1; \
	fi; \
	echo "passed: kernel/$(1) on the board"
endef

# The kernel on the 8 MB build of the Tang Nano 20K with its bridge paired,
# and the figures of the documents. On `asc_reftrace_8m` first: the
# sessions of `board-tang`, `kernel/showcase` and `kernel/tour` as
# `kernel-suite` runs them, and `board/time8m.s`. Then on the board: the
# sessions of `board-kernel`, with the lines of the first part; the showcase,
# with the presses of `BOARD_SHOWCASE_PRESSES`, and the tour, each of which
# must show the lines of `SHOWCASE_LINES` that the emulator shows; and
# `time8m`, whose lines must be those of the emulator with other numbers.
# The target prints the times of `time8m` with the longest blit of 128 x 64
# from the SDRAM in the chip's clocks, and the RAM that the kernel reports.
# The bridge has its firmware with the disk of 64 sectors. The target is
# not a part of `make`: it needs the boards on the table.
.PHONY: board-tang-8m
board-tang-8m: board-ready rach2 $(REFTRACE_8M) $(ASA)
	@$(MAKE) --no-print-directory board-tang $(BOARD_8M)
	@$(REFTRACE_8M) $(REFTRACE_FLAGS) -n $(KERNEL_MAX_RETIRED) -u "$(SHOWCASE_END)" -d $(SHOWCASE_DISK) \
	  -e $(call expect,showcase.events) -i kernel/showcase.in -o $(BOARD_8M_DIR)/showcase.out $(KERNEL) \
	  > $(BOARD_8M_DIR)/showcase.log 2>&1 || { cat $(BOARD_8M_DIR)/showcase.log; echo "FAILED: kernel/showcase on asc_reftrace_8m"; exit 1; }
	@$(REFTRACE_8M) $(REFTRACE_FLAGS) -n $(KERNEL_MAX_RETIRED) -u "$(SHOWCASE_END)" -d $(SHOWCASE_DISK) \
	  -i kernel/tour.in -o $(BOARD_8M_DIR)/tour.out $(KERNEL) \
	  > $(BOARD_8M_DIR)/tour.log 2>&1 || { cat $(BOARD_8M_DIR)/tour.log; echo "FAILED: kernel/tour on asc_reftrace_8m"; exit 1; }
	@$(ASA) board/time8m.s $(BOARD_8M_DIR)/time8m.bin
	@$(REFTRACE_8M) $(REFTRACE_FLAGS) -n $(KERNEL_MAX_RETIRED) -d $(SHOWCASE_DISK) -o $(BOARD_8M_DIR)/time8m.out $(BOARD_8M_DIR)/time8m.bin \
	  > $(BOARD_8M_DIR)/time8m.log 2>&1 || { cat $(BOARD_8M_DIR)/time8m.log; echo "FAILED: board/time8m on asc_reftrace_8m"; exit 1; }
	@echo "passed: kernel/showcase, kernel/tour and board/time8m on asc_reftrace_8m, in $(BOARD_8M_DIR)"
	@$(MAKE) --no-print-directory -f board/suite.mk board-kernel $(BOARD_8M)
	@$(BRIDGE_KEPT) disk put $(SHOWCASE_DISK)
	@$(SESSION_KEPT) $(KERNEL) $(BOARD_8M_DIR)/showcase.board --input kernel/showcase.in --until "$(SHOWCASE_END)" \
	  --for $(BOARD_KERNEL_SECONDS) --press-on "hold it for two seconds to end" \
	  --press-on "a hold of two seconds ends the program" --presses "$(BOARD_SHOWCASE_PRESSES)" || exit 1; \
	$(call BOARD_SHOWCASE_CHECK,showcase)
	@$(BRIDGE_KEPT) disk put $(SHOWCASE_DISK)
	@$(SESSION_KEPT) $(KERNEL) $(BOARD_8M_DIR)/tour.board --input kernel/tour.in --until "$(SHOWCASE_END)" \
	  --for $(BOARD_KERNEL_SECONDS) || exit 1; \
	$(call BOARD_SHOWCASE_CHECK,tour)
	@$(SESSION_KEPT) $(BOARD_8M_DIR)/time8m.bin $(BOARD_8M_DIR)/time8m.board --until "time8m: done" --for 60 \
	  > $(BOARD_8M_DIR)/time8m.counts; \
	status=$$?; cat $(BOARD_8M_DIR)/time8m.counts; \
	if [ $$status -ne 0 ]; then tail -3 $(BOARD_8M_DIR)/time8m.board; exit 1; fi; \
	sed 's/[0-9][0-9]*/N/g' $(BOARD_8M_DIR)/time8m.out > $(BOARD_8M_DIR)/time8m.lines; \
	{ tr -d '\r' < $(BOARD_8M_DIR)/time8m.board; echo; } | sed 's/[0-9][0-9]*/N/g' > $(BOARD_8M_DIR)/time8m.board.lines; \
	if ! diff -u $(BOARD_8M_DIR)/time8m.lines $(BOARD_8M_DIR)/time8m.board.lines; then \
		echo "FAILED: board/time8m on the board (the console output differs)"; exit 1; \
	fi; \
	echo "passed: board/time8m on the board"; \
	tr -d '\r' < $(BOARD_8M_DIR)/time8m.board | grep -v 'done$$'; \
	hz=`sed -n 's/.*clock \([0-9]*\) Hz$$/\1/p' $(BOARD_8M_DIR)/time8m.counts`; \
	us=`sed -n 's/^time8m: a blit of 128 x 64 from the SDRAM: longest \([0-9]*\) us.*/\1/p' $(BOARD_8M_DIR)/time8m.board`; \
	echo "board-tang-8m: the longest blit of 128 x 64 from the SDRAM: $$us us, $$((us * hz / 1000000)) clocks of the chip at $$hz Hz"; \
	echo "board-tang-8m: rach2 reports `tr -d '\r' < $(BOARD_8M_DIR)/showcase.board | grep -m 1 ' KB RAM, '`"

# Checks the console of a session of Linux in the file $(1), which ends with
# the text that ended its run: the kernel must report no fault of its own,
# and the console from the first prompt on, masked by the variable $(3), must
# be the lines of $(2). $(4) names the run.
define BOARD_LINUX_CHECK
	if grep -E -q '$(BOARD_LINUX_BAD)' $(1); then \
		echo "FAILED: $(4) (the kernel has reported a fault of its own)"; exit 1; \
	fi; \
	{ tr -d '\r' < $(1); echo; } | sed -n '/^# /,$$p' | $($(3)) > $(1).lines; \
	if ! diff -u $(2) $(1).lines; then \
		echo "FAILED: $(4) (the console output differs)"; exit 1; \
	fi
endef

# Linux on the 8 MB build of the Tang Nano 20K with its bridge paired: the
# two sessions of `linux-mmu/` from the disk of its `board-disk`, the second
# from the disk that the first leaves, and the session of `linux/` from a
# disk of the same size with the kernel without the MMU. Each session runs
# on `asc_reftrace_8m` and then on the board, up to the text that ends it in
# its suite, and must show the lines of the suite's `.expect` file. The
# target prints the figures of the documents for each kernel: its size and
# the seconds in which the loader reads it from the disk, the seconds to the
# shell's first prompt and the instructions of the emulator up to there,
# and the RAM that Linux reports. The bridge has its firmware with the size
# of the disks, which the target prints. The target is not a part of
# `make`; the first session with the MMU takes the longest.
# The folder, the runs and the disks reach the shell in its environment, so no
# character of a name (a space, a "[", a quote) can split a path, match other
# files or break a command; the recipe uses them only inside double quotes, and
# override keeps the command line and the environment from replacing them
override TANG_LOG_ROOT=$(BOARD_8M_DIR)
override TANG_8M_DIR=$(BOARD_8M_DIR)/linux-$(ASC2_BOARD_RUN_NAME)
override TANG_MMU_DISK=$(BOARD_LINUX_MMU_DISK)
override TANG_MMU_DISK_HERE=$(BOARD_LINUX_MMU_DISK_HERE)
override TANG_LINUX_DISK=$(BOARD_LINUX_DISK)
export TANG_LOG_ROOT TANG_8M_DIR TANG_MMU_DISK TANG_MMU_DISK_HERE TANG_LINUX_DISK
.PHONY: board-tang-8m-linux
board-tang-8m-linux: board-ready llvm $(REFTRACE_8M)
	@mkdir -p "$$TANG_LOG_ROOT" && mkdir "$$TANG_8M_DIR"
	@echo "Tang Linux session logs: $$TANG_8M_DIR"
	@python3 board/tang_disks.py "$$TANG_MMU_DISK" "$$TANG_LINUX_DISK" "$$TANG_8M_DIR"
	@$(MAKE) -C linux-mmu board-disk BOARD_DISK_OUT="$$TANG_MMU_DISK_HERE" > "$$TANG_8M_DIR/linux-mmu.build" 2>&1 || { tail -20 "$$TANG_8M_DIR/linux-mmu.build"; exit 1; }
	@$(MAKE) -C linux kernel > "$$TANG_8M_DIR/linux.build" 2>&1 || { tail -20 "$$TANG_8M_DIR/linux.build"; exit 1; }
	@$(MAKE) -C ../asc2-linux/boot all > "$$TANG_8M_DIR/boot.build" 2>&1 || { tail -20 "$$TANG_8M_DIR/boot.build"; exit 1; }
	@secs=$$((`wc -c < "$$TANG_MMU_DISK"` / 4096)); \
	[ ! "$$TANG_LINUX_DISK" -ef "$$TANG_MMU_DISK" ] || { echo "FAILED: board-tang-8m-linux (BOARD_LINUX_DISK $$TANG_LINUX_DISK is the file of BOARD_LINUX_MMU_DISK, which the second disk would replace)"; exit 1; }; \
	sh ../asc2-linux/boot/mkdisk.sh "$(BOARD_LINUX_IMAGE)" 0x00030000 0x00030000 "" "$$TANG_LINUX_DISK" $$((secs * 4)) || exit 1; \
	echo "board-tang-8m-linux: both disks have $$secs sectors: the bridge needs the firmware built with -DDISK_SECS=$$secs"
	@for name in linux-mmu-session1 linux-session; do \
		disk="$$TANG_MMU_DISK"; if [ "$$name" = linux-session ]; then disk="$$TANG_LINUX_DISK"; fi; \
		$(REFTRACE_8M) -q -c -n $(BOARD_LINUX_RETIRED) -u "# " -d "$$disk" -o /dev/null $(LINUX_LOADER) \
		  > "$$TANG_8M_DIR/$$name.boot" || { echo "FAILED: the boot of $$disk on asc_reftrace_8m (no prompt)"; exit 1; }; \
	done
	@$(REFTRACE_8M) -q -n $(BOARD_LINUX_RETIRED) -u "reboot: Restarting system" -i linux-mmu/session1.in -p "# " \
	  -d "$$TANG_MMU_DISK" -s "$$TANG_8M_DIR/linux-mmu-session1.img" -o "$$TANG_8M_DIR/linux-mmu-session1.out" \
	  $(LINUX_LOADER) > /dev/null || { echo "FAILED: linux-mmu/session1 on asc_reftrace_8m (no reboot)"; exit 1; }; \
	$(call BOARD_LINUX_CHECK,"$$TANG_8M_DIR/linux-mmu-session1.out",linux-mmu/session1.expect,BOARD_LINUX_MMU_MASK,linux-mmu/session1 on asc_reftrace_8m)
	@$(REFTRACE_8M) -q -n $(BOARD_LINUX_RETIRED) -u "reboot: System halted" -i linux-mmu/session2.in -p "# " \
	  -d "$$TANG_8M_DIR/linux-mmu-session1.img" -o "$$TANG_8M_DIR/linux-mmu-session2.out" \
	  $(LINUX_LOADER) > /dev/null || { echo "FAILED: linux-mmu/session2 on asc_reftrace_8m (no halt)"; exit 1; }; \
	$(call BOARD_LINUX_CHECK,"$$TANG_8M_DIR/linux-mmu-session2.out",linux-mmu/session2.expect,BOARD_LINUX_MMU_MASK,linux-mmu/session2 on asc_reftrace_8m)
	@$(REFTRACE_8M) -q -n $(BOARD_LINUX_RETIRED) -u "reboot: System halted" -i linux/session.in -p "# " \
	  -d "$$TANG_LINUX_DISK" -o "$$TANG_8M_DIR/linux-session.out" \
	  $(LINUX_LOADER) > /dev/null || { echo "FAILED: linux/session on asc_reftrace_8m (no halt)"; exit 1; }; \
	$(call BOARD_LINUX_CHECK,"$$TANG_8M_DIR/linux-session.out",linux/session.expect,BOARD_LINUX_MASK,linux/session on asc_reftrace_8m)
	@echo "passed: the sessions of Linux from the disks of the board on asc_reftrace_8m, in $$TANG_8M_DIR"
	@$(BRIDGE_KEPT) disk put "$$TANG_MMU_DISK"
	@$(SESSION_KEPT) $(LINUX_LOADER) "$$TANG_8M_DIR/linux-mmu-session1.board" --input linux-mmu/session1.in --prompt "# " \
	  --until "reboot: Restarting system" --for $(BOARD_LINUX_SECONDS) --mark "loader: starting the kernel" --mark "# " \
	  > "$$TANG_8M_DIR/linux-mmu-session1.counts"; \
	status=$$?; cat "$$TANG_8M_DIR/linux-mmu-session1.counts"; [ $$status -eq 0 ] || exit 1; \
	$(call BOARD_LINUX_CHECK,"$$TANG_8M_DIR/linux-mmu-session1.board",linux-mmu/session1.expect,BOARD_LINUX_MMU_MASK,linux-mmu/session1 on the board); \
	echo "passed: linux-mmu/session1 on the board"
	@$(SESSION_KEPT) $(LINUX_LOADER) "$$TANG_8M_DIR/linux-mmu-session2.board" --input linux-mmu/session2.in --prompt "# " \
	  --until "reboot: System halted" --for $(BOARD_LINUX_SECONDS) > "$$TANG_8M_DIR/linux-mmu-session2.counts"; \
	status=$$?; cat "$$TANG_8M_DIR/linux-mmu-session2.counts"; [ $$status -eq 0 ] || exit 1; \
	$(call BOARD_LINUX_CHECK,"$$TANG_8M_DIR/linux-mmu-session2.board",linux-mmu/session2.expect,BOARD_LINUX_MMU_MASK,linux-mmu/session2 on the board); \
	echo "passed: linux-mmu/session2 on the board, from the disk that session1 has left"
	@$(BRIDGE_KEPT) disk put "$$TANG_LINUX_DISK"
	@$(SESSION_KEPT) $(LINUX_LOADER) "$$TANG_8M_DIR/linux-session.board" --input linux/session.in --prompt "# " \
	  --until "reboot: System halted" --for $(BOARD_LINUX_SECONDS) --mark "loader: starting the kernel" --mark "# " \
	  > "$$TANG_8M_DIR/linux-session.counts"; \
	status=$$?; cat "$$TANG_8M_DIR/linux-session.counts"; [ $$status -eq 0 ] || exit 1; \
	$(call BOARD_LINUX_CHECK,"$$TANG_8M_DIR/linux-session.board",linux/session.expect,BOARD_LINUX_MASK,linux/session on the board); \
	echo "passed: linux/session on the board"
	@for name in linux-mmu-session1 linux-session; do \
		disk="$$TANG_MMU_DISK"; if [ "$$name" = linux-session ]; then disk="$$TANG_LINUX_DISK"; fi; \
		bytes=`od -An -tu4 -j 1032 -N 4 "$$disk" | tr -d ' '`; \
		magic=`od -An -c -j 1024 -N 4 "$$disk" | tr -d ' '`; size=`wc -c < "$$disk" | tr -d ' '`; \
		[ "$$magic" = ALMK ] && [ -n "$$bytes" ] && [ "$$bytes" -gt 0 ] && [ "$$bytes" -le "$$((size - 4096))" ] || { echo "FAILED: board-tang-8m-linux ($$name: $$disk has no kernel header, ALMK at byte 1024 and a kernel that fits after the first 4096 bytes of the $$size-byte disk)"; exit 1; }; \
		load=`sed -n 's/.*starting the kernel. after \([0-9.]*\) s$$/\1/p' "$$TANG_8M_DIR/$$name.counts"`; \
		prompt=`sed -n 's/.*# . after \([0-9.]*\) s$$/\1/p' "$$TANG_8M_DIR/$$name.counts"`; \
		retired=`sed -n 's/^retired //p' "$$TANG_8M_DIR/$$name.boot"`; \
		[ -n "$$bytes" ] && [ -n "$$load" ] && [ -n "$$prompt" ] && [ -n "$$retired" ] || { echo "FAILED: board-tang-8m-linux ($$name: a measurement could not be read: kernel bytes '$$bytes', load '$$load' s, prompt '$$prompt' s, retired '$$retired')"; exit 1; }; \
		awk -v s="$$load" 'BEGIN { exit !(s + 0 > 0) }' || { echo "FAILED: board-tang-8m-linux ($$name: the load time '$$load' s is not above 0)"; exit 1; }; \
		kbs=`awk -v b="$$bytes" -v s="$$load" 'BEGIN { printf "%.0f", b / 1024 / s }'` && [ -n "$$kbs" ] || { echo "FAILED: board-tang-8m-linux ($$name: no speed could be worked out from $$bytes bytes in $$load s)"; exit 1; }; \
		echo "board-tang-8m-linux: $$name: the loader reads the kernel of $$bytes bytes in $$load s," \
		  "$$kbs KB/s;" \
		  "the shell's first prompt after $$prompt s, $$retired instructions on asc_reftrace_8m"; \
	done
	@mem=`tr -d '\r' < "$$TANG_8M_DIR/linux-mmu-session1.board" | grep '^Mem:'`; [ -n "$$mem" ] || { echo "FAILED: board-tang-8m-linux (linux-mmu-session1: no memory line in its session)"; exit 1; }; echo "board-tang-8m-linux: linux-mmu-session1: free: $$mem"
	@mem=`tr -d '\r' < "$$TANG_8M_DIR/linux-session.board" | grep -E '^Mem(Total|Free):' | tr -s ' ' | paste -s -d ',' - | sed 's/,/, /'`; [ -n "$$mem" ] || { echo "FAILED: board-tang-8m-linux (linux-session: no memory line in its session)"; exit 1; }; echo "board-tang-8m-linux: linux-session: $$mem"

# The keyboard on the board: the Pico sends three bytes as a keyboard does,
# and `board/keys.s` prints what the keyboard controller of the chip got.
# The emulator runs the program first, with the same bytes. `board-suite`
# runs it first of all. It needs the two wires of the keyboard: from GP16
# and GP17 of the Pico to the two keyboard pins of the board.
.PHONY: board-keys
board-keys: board-ready $(REFTRACE) $(ASA)
	@mkdir -p $(BOARD_BUILD_DIR)
	@$(ASA) board/keys.s $(BOARD_BUILD_DIR)/keys.bin
	@if ! $(REFTRACE) $(REFTRACE_FLAGS) -e board/keys.events -o $(BOARD_BUILD_DIR)/keys.out $(BOARD_BUILD_DIR)/keys.bin \
	      2> $(BOARD_BUILD_DIR)/keys.log || ! cmp -s board/keys.expect $(BOARD_BUILD_DIR)/keys.out; then \
		cat $(BOARD_BUILD_DIR)/keys.log; \
		echo "FAILED: board/keys on the emulator"; \
		exit 1; \
	fi
	@$(BRIDGE_KEPT) check $(BOARD_BUILD_DIR)/keys.bin board/keys.expect --keys "$(BOARD_KEYS)" --for 10

# The push button on the board: the program sleeps, and each of two presses
# wakes it with an interrupt. The bridge presses the button itself, with its
# command `press`, so nobody has to stand at the table. `board-suite` runs
# it too.
.PHONY: board-button
board-button: board-ready $(ASA) $(REFTRACE)
	@mkdir -p $(BOARD_BUILD_DIR)
	@$(ASA) board/button.s $(BOARD_BUILD_DIR)/button.bin
	@if ! $(REFTRACE) $(REFTRACE_FLAGS) -e board/button.events -o $(BOARD_BUILD_DIR)/button.out $(BOARD_BUILD_DIR)/button.bin \
	      2> $(BOARD_BUILD_DIR)/button.log || ! cmp -s board/button.expect $(BOARD_BUILD_DIR)/button.out; then \
		cat $(BOARD_BUILD_DIR)/button.log; \
		echo "FAILED: board/button on the emulator"; \
		exit 1; \
	fi
	@$(BRIDGE_KEPT) check $(BOARD_BUILD_DIR)/button.bin board/button.expect --press "$(BOARD_PRESSES)" --for 10

# The screen on the board: the scenes of `../asc2-demos/` run on the chip,
# and the last frame that the bridge has sent to the display must be the
# frame that the emulator shows, pixel for pixel. Whether the glass shows
# it is for the eye. `board-suite` runs it too.
.PHONY: board-screen
board-screen: board-ready
	@$(MAKE) -s -C ../asc2-demos check
	@$(BRIDGE_KEPT) check ../asc2-demos/build/scenes.bin ../asc2-demos/scenes.expect --frame ../asc2-demos/scenes.frame --for 60

# The debug port on the board: the start of a C program runs one
# instruction at a time, and around every step the debug port of the chip
# must show the address and the instruction that the emulator has there.
# `board-suite` runs it too. It needs the three wires of the debug port:
# from GP18, GP19, and GP20 of the Pico to pins 1, 3, and 5 of the board's
# header.
.PHONY: board-regs
board-regs: board-ready c-suite
	@mkdir -p $(BOARD_BUILD_DIR)
	@$(REFTRACE) -n $(BOARD_STEPS) $(C_BUILD_DIR)/$(BOARD_STEPS_TEST).bin > $(BOARD_BUILD_DIR)/steps.trace 2> /dev/null; \
	$(BRIDGE_KEPT) check $(C_BUILD_DIR)/$(BOARD_STEPS_TEST).bin $(C_BUILD_DIR)/$(BOARD_STEPS_TEST).expect \
	  --steps $(BOARD_BUILD_DIR)/steps.trace --regs

# The lock of the debug port on the board: `board/lock.s` locks the port.
# The bridge reads the port before the first instruction, where it must be
# open, and after the last line of the program, where it must show the lock
# and no register. `board-suite` runs it before `board-regs`, which reads
# the registers of the next program through the port: the reset has opened
# it. It needs the three wires of the debug port.
.PHONY: board-lock
board-lock: board-ready $(ASA) $(REFTRACE)
	@mkdir -p $(BOARD_BUILD_DIR)
	@$(ASA) board/lock.s $(BOARD_BUILD_DIR)/lock.bin
	@if ! $(REFTRACE) $(REFTRACE_FLAGS) -o $(BOARD_BUILD_DIR)/lock.out $(BOARD_BUILD_DIR)/lock.bin \
	      2> $(BOARD_BUILD_DIR)/lock.log || ! cmp -s board/lock.expect $(BOARD_BUILD_DIR)/lock.out; then \
		cat $(BOARD_BUILD_DIR)/lock.log; \
		echo "FAILED: board/lock on the emulator"; \
		exit 1; \
	fi
	@$(BRIDGE_KEPT) check $(BOARD_BUILD_DIR)/lock.bin board/lock.expect --lock --for 10

# Prints the time of the same jobs on the board, in microseconds by the clock
# of the bridge (`gain/gain_time.py`). `make gain` in `chip` prints their
# clocks on the simulated chip.
.PHONY: board-gain
board-gain: board-ready $(ASA) $(REFTRACE)
	BRIDGE_BOARD_FILE="$$ASC2_BOARD_RUN/board.id" python3 -I gain/gain_time.py board $(ASA) $(REFTRACE) ../asc2-bridge/host/bridge.py build/gain-board
