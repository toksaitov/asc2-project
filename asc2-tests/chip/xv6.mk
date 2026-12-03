# xv6 on the chip with 8 MB of RAM. The xv6 of `../../asc2-xv6/` runs as
# the firmware with its `fs.img` as the disk, and every instruction is
# compared with asc_reftrace_8m by RUN_IN_STEP of the Makefile beside this
# one.

XV6_DIR=../../asc2-xv6
XV6=$(XV6_DIR)/build/xv6.bin
XV6_DISK=$(XV6_DIR)/build/fs.img

# The last words of the `README` of xv6, which the session prints last. xv6
# has no call that stops the machine, so the run stops at them.
XV6_END=run "make qemu".

# A line that `ls` of xv6 prints: a name, the type, the inode, and the size
# in bytes. The sizes change with the code, so these lines are checked
# against the saved disk, as `xv6/disk.py` of the tests reads it.
XV6_LS_LINE='^[^ ][^ ]*  *[123] [0-9][0-9]* [0-9][0-9]*$$'

# Boots xv6 to the first prompt of its shell and prints the instructions and
# the transactions on the bus of the boot, and their time at the bus rate of
# the real chip. Then types `xv6/session.in`, a line at each prompt, to the
# end of `cat README`. The session's console without the lines of `ls` must
# be `xv6/session.expect`, and those lines what `disk.py` reads from the
# saved disk. RUN_IN_STEP hashes the line `retired N` with the trace, so the
# count of a second run of the emulator alone is the chip's count as well.
.PHONY: xv6-8m
xv6-8m: $(TRACE_8M) $(REFTRACE_8M)
	@$(MAKE) -C $(XV6_DIR) all > $(BUILD_DIR)/xv6.log 2>&1 || { tail -20 $(BUILD_DIR)/xv6.log; exit 1; }
	@mkdir -p $(BUILD_DIR)/emu-8m $(BUILD_DIR)/chip-8m
	@name=xv6_boot; image=$(XV6); args="-d $(XV6_DISK)"; until='$$ '; \
	$(call RUN_IN_STEP,$(REFTRACE_8M),$(TRACE_8M),emu-8m,chip-8m); \
	count=`$(REFTRACE_8M) -r -q -n $(PROGRAM_MAX_RETIRED) -u '$$ ' -d $(XV6_DISK) -o /dev/null $(XV6) | \
	  sed -n 's/^retired \([1-9][0-9]*\)$$/\1/p'`; \
	if [ -z "$$count" ]; then echo "FAILED: xv6_boot (no count of instructions)"; exit 1; fi; \
	trans=`cat $(BUILD_DIR)/chip-8m/xv6_boot.trans`; \
	echo "xv6_boot: $$count instructions, $$trans transactions on the bus, `echo "scale=1; $$trans / $(BUS_RATE)" | bc` s at $(BUS_RATE) a second"
	@name=xv6_session; image=$(XV6); args="-d $(XV6_DISK) -i xv6/session.in"; \
	prompt='$$ '; until='$(XV6_END)'; \
	$(call RUN_IN_STEP,$(REFTRACE_8M),$(TRACE_8M),emu-8m,chip-8m)
	@out=$(BUILD_DIR)/chip-8m/xv6_session; \
	{ cat $$out.out; echo; } > $$out.lines; \
	grep $(XV6_LS_LINE) $$out.lines > $$out.ls; \
	grep -v $(XV6_LS_LINE) $$out.lines > $$out.rest; \
	python3 -I ../xv6/disk.py ls $$out.img / > $$out.list || exit 1; \
	if ! cmp -s $$out.list $$out.ls; then \
		diff $$out.list $$out.ls; \
		echo "FAILED: xv6_session (ls does not print the files of the disk)"; \
		exit 1; \
	fi; \
	if ! cmp -s xv6/session.expect $$out.rest; then \
		diff xv6/session.expect $$out.rest; \
		echo "FAILED: xv6_session (the console output differs)"; \
		exit 1; \
	fi; \
	echo "passed: xv6_session (ls, a pipe and cat)"
