FOLDER_VARIABLES=BUILD_DIR
include ../../folders.mk

CC=gcc
CFLAGS=-g -std=c11
ASA=../../asc2-assembler/asa
BUILD_DIR=build

# The amount of RAM of the second runner: 8 MB, all that fits below the boot ROM
RAM_SIZE_8M=0x800000

# The number of instructions whose addresses a runner remembers, `LAST_MAX` of `asc_reftrace.c`
LAST_MAX=4096

.PHONY: all
all: asc_reftrace asc_reftrace_8m

asc_reftrace: asc_reftrace.c trace_common.h ../../asc2-emulated/asc.h ../../asc2-emulated/firmware_elf.h
	$(CC) $(CFLAGS) -o $@ $<

# Optimized: a kernel that needs this much RAM runs hundreds of millions of instructions
asc_reftrace_8m: asc_reftrace.c trace_common.h ../../asc2-emulated/asc.h ../../asc2-emulated/firmware_elf.h
	$(CC) $(CFLAGS) -O2 -DRAM_SIZE=$(RAM_SIZE_8M) -DPROGRAM_NAME='"asc_reftrace_8m"' -o $@ $<

# The machine of the 8 MB build of the Tang Nano 20K: 8 MB of RAM, of
# which the disk of the RP2040 reaches the 192 KB of its own at the bottom
asc_reftrace_tang: asc_reftrace.c trace_common.h ../../asc2-emulated/asc.h ../../asc2-emulated/firmware_elf.h
	$(CC) $(CFLAGS) -O2 -DRAM_SIZE=$(RAM_SIZE_8M) -DRP_DMA_SIZE=0x30000 -DPROGRAM_NAME='"asc_reftrace_tang"' -o $@ $<

$(ASA): ../../asc2-assembler/asa.c ../../asc2-emulated/asc.h ../../asc2-emulated/firmware_elf.h
	$(MAKE) -C ../../asc2-assembler all

# Runs `ram.s` on both runners. Each must print its own amount of RAM and
# reach the last word of it. On the second one, the count of `-c` must be the
# number of rows of the trace, `-u` must end the run at its text with a
# smaller count, and a text that the program never prints or a limit that
# comes before the text must end the run with the status 4. With `-f`, the run
# to the end of the text and the run to the halt must both end with the status
# 0 and leave the same screen: `ram.s` never draws, so the screen is the
# console's and the run to the text ends with its last byte on it. `-l` must
# write an address for every instruction of the short run to the halt.
# Then `last.s` stops the second runner with a double fault after more
# instructions than it remembers: the file of `-l` must have $(LAST_MAX)
# lines, the first of them with the number of the instruction that many
# before the end, and its last lines, with the symbols of `last.map`, must be
# those of `last.expect`; without `-l` the same lines must go to stderr,
# still when the file of `-f` cannot be written, and the run must end with
# the status 2 when that file or stderr fails. Each count is checked to be a
# number before it is compared.
# `prompt.s` reads three lines as a shell does: with `-p` the console must
# show each line of `prompt.in` after its prompt, as `prompt.expect` has
# them, and without `-p` the program must find the lines that came before
# their prompt and fail. With `-j` the first call of `job` in `window.s`
# must take 4 instructions and 4 bus requests, and a call that never
# returns must print no count. The check assembles the programs and writes every
# output in a scratch directory of its own under `build/tmp`, removed on
# every exit, so that two checks can run at once.
.PHONY: check
check: all $(ASA)
	@mkdir -p $(BUILD_DIR)/tmp && tmp=$$(mktemp -d $(BUILD_DIR)/tmp/check.XXXXXX) || exit 1; \
	trap 'rm -rf "$$tmp"' EXIT; \
	trap 'exit 1' HUP INT TERM; \
	$(ASA) ram.s $$tmp/ram.bin || exit 1; \
	for run in asc_reftrace:00030000 asc_reftrace_8m:00800000; do \
		runner=$${run%%:*}; \
		./$$runner -q -r -c -o $$tmp/$$runner.out $$tmp/ram.bin > $$tmp/$$runner.count; \
		status=$$?; \
		if [ $$status -ne 0 ]; then \
			echo "FAILED: ram on $$runner (status $$status)"; \
			exit 1; \
		fi; \
		if [ "$$(cat $$tmp/$$runner.out)" != "ram $${run##*:}" ]; then \
			echo "FAILED: ram on $$runner (the console shows '$$(cat $$tmp/$$runner.out)' and not 'ram $${run##*:}')"; \
			exit 1; \
		fi; \
		echo "passed: ram on $$runner (ram $${run##*:}, $$(cat $$tmp/$$runner.count))"; \
	done; \
	./asc_reftrace --ram 8M -q -c -o $$tmp/ram-option.out $$tmp/ram.bin > $$tmp/ram-option.count || exit 1; \
	cmp $$tmp/ram-option.out $$tmp/asc_reftrace_8m.out || exit 1; \
	cmp $$tmp/ram-option.count $$tmp/asc_reftrace_8m.count || exit 1; \
	if ./asc_reftrace --ram 7 $$tmp/ram.bin > /dev/null 2>&1; then exit 1; fi; \
	echo "passed: --ram 8M runs the 8 MB machine and a partial page is refused"; \
	./asc_reftrace_8m -r -c $$tmp/ram.bin > $$tmp/ram.trace; \
	rows=$$(grep -c '^[0-9]' $$tmp/ram.trace); \
	if [ "$$(tail -n 1 $$tmp/ram.trace)" != "retired $$rows" ]; then \
		echo "FAILED: -c (the trace has $$rows rows and ends with '$$(tail -n 1 $$tmp/ram.trace)')"; \
		exit 1; \
	fi; \
	echo "passed: -c (retired $$rows, the rows of the trace)"; \
	./asc_reftrace_8m -q -r -u "ram 00800000" -o $$tmp/until.out $$tmp/ram.bin > $$tmp/until.count; \
	status=$$?; \
	until=$$(sed -n 's/^retired //p' $$tmp/until.count); \
	case $$until in ''|*[!0-9]*) until=$$rows ;; esac; \
	if [ $$status -ne 0 ] || [ "$$(cat $$tmp/until.out)" != "ram 00800000" ] || [ "$$until" -ge $$rows ]; then \
		echo "FAILED: -u (status $$status, the console shows '$$(cat $$tmp/until.out)', '$$(cat $$tmp/until.count)' of $$rows)"; \
		exit 1; \
	fi; \
	echo "passed: -u at its text (retired $$until of $$rows)"; \
	./asc_reftrace_8m -q -r -u "ram 00030000" $$tmp/ram.bin > /dev/null 2> $$tmp/until.log; \
	status=$$?; \
	if [ $$status -ne 4 ]; then \
		echo "FAILED: -u with a text that is never printed (status $$status, expected 4)"; \
		exit 1; \
	fi; \
	echo "passed: -u with a text that is never printed (status 4)"; \
	./asc_reftrace_8m -q -r -n $$((until - 1)) -u "ram 00800000" $$tmp/ram.bin > /dev/null 2> $$tmp/until.log; \
	status=$$?; \
	if [ $$status -ne 4 ]; then \
		echo "FAILED: -u with the limit before its text (status $$status, expected 4)"; \
		exit 1; \
	fi; \
	echo "passed: -u with the limit before its text (status 4)"; \
	text=$$(printf 'ram 00800000\n.'); \
	./asc_reftrace_8m -q -r -f $$tmp/ram.frame $$tmp/ram.bin > /dev/null; \
	status=$$?; \
	./asc_reftrace_8m -q -r -u "$${text%.}" -f $$tmp/until.frame $$tmp/ram.bin > /dev/null; \
	until_status=$$?; \
	if [ $$status -ne 0 ] || [ $$until_status -ne 0 ]; then \
		echo "FAILED: -u with -f (status $$status to the end, $$until_status to the text)"; \
		exit 1; \
	fi; \
	if ! cmp -s $$tmp/ram.frame $$tmp/until.frame; then \
		echo "FAILED: -u with -f (the screen at the end of the text differs from the screen at the end of the run)"; \
		exit 1; \
	fi; \
	echo "passed: -u with -f (the console's screen holds the last byte of the text)"; \
	./asc_reftrace_8m -q -r -l $$tmp/ram.last $$tmp/ram.bin; \
	status=$$?; \
	lines=$$(grep -c '^[0-9]* [0-9a-f]*$$' $$tmp/ram.last); \
	if [ $$status -ne 0 ] || [ ! -f $$tmp/ram.last ] || [ "$$lines" -ne $$rows ] || [ "$$(wc -l < $$tmp/ram.last)" -ne $$rows ]; then \
		echo "FAILED: -l (status $$status; the file has $$lines lines of a number and an address for $$rows instructions)"; \
		exit 1; \
	fi; \
	echo "passed: -l of a short run ($$rows addresses)"; \
	$(ASA) last.s $$tmp/last.bin || exit 1; \
	./asc_reftrace_8m -q -c -l $$tmp/last.out -y last.map $$tmp/last.bin > $$tmp/last.count 2> $$tmp/last.log; \
	status=$$?; \
	if [ $$status -ne 3 ]; then \
		cat $$tmp/last.log; \
		echo "FAILED: last (status $$status, expected 3)"; \
		exit 1; \
	fi; \
	if [ ! -f $$tmp/last.out ]; then \
		echo "FAILED: last (no file of -l)"; \
		exit 1; \
	fi; \
	retired=$$(sed -n 's/^retired //p' $$tmp/last.count); \
	lines=$$(wc -l < $$tmp/last.out); \
	first=$$(sed -n '1s/ .*//p' $$tmp/last.out); \
	case $$retired/$$first in \
		/* | */ | */*/* | *[!0-9/]*) \
			echo "FAILED: last (the count '$$retired' or the first number '$$first' of the file is no number)"; \
			exit 1 ;; \
	esac; \
	if [ "$$lines" -ne $(LAST_MAX) ] || [ "$$first" -ne $$((retired - $(LAST_MAX))) ]; then \
		echo "FAILED: last (the file has $$lines lines from the instruction $$first on, and $$retired have retired)"; \
		exit 1; \
	fi; \
	tail -n $$(wc -l < last.expect) $$tmp/last.out > $$tmp/last.tail; \
	if ! cmp -s last.expect $$tmp/last.tail; then \
		echo "FAILED: last (the last instructions differ from last.expect)"; \
		exit 1; \
	fi; \
	echo "passed: last (the last $(LAST_MAX) of $$retired instructions, with their symbols)"; \
	./asc_reftrace_8m -q -y last.map $$tmp/last.bin 2> $$tmp/stderr.log; \
	status=$$?; \
	tail -n $$(wc -l < last.expect) $$tmp/stderr.log > $$tmp/stderr.tail; \
	if [ $$status -ne 3 ] || [ "$$(grep -c '^[0-9]* [0-9a-f]* ' $$tmp/stderr.log)" -ne $(LAST_MAX) ] || \
	   ! cmp -s last.expect $$tmp/stderr.tail; then \
		echo "FAILED: last without -l (status $$status; stderr lacks the last $(LAST_MAX) instructions of last.expect)"; \
		exit 1; \
	fi; \
	echo "passed: last without -l (the last $(LAST_MAX) instructions on stderr)"; \
	./asc_reftrace_8m -q -y last.map -f $$tmp/none/screen.txt $$tmp/last.bin 2> $$tmp/stderr.log; \
	status=$$?; \
	if [ $$status -ne 2 ] || [ "$$(grep -c '^[0-9]* [0-9a-f]* ' $$tmp/stderr.log)" -ne $(LAST_MAX) ]; then \
		echo "FAILED: last with a screen file that cannot be written (status $$status, expected 2; stderr lacks the last $(LAST_MAX) instructions)"; \
		exit 1; \
	fi; \
	echo "passed: last with a screen file that cannot be written (status 2, the last $(LAST_MAX) instructions on stderr)"; \
	if [ -c /dev/full ]; then \
		./asc_reftrace_8m -q -y last.map $$tmp/last.bin 2> /dev/full; \
		status=$$?; \
		if [ $$status -ne 2 ]; then \
			echo "FAILED: last to a full stderr (status $$status, expected 2)"; \
			exit 1; \
		fi; \
		echo "passed: last to a full stderr (status 2)"; \
	fi; \
	$(ASA) prompt.s $$tmp/prompt.bin || exit 1; \
	./asc_reftrace_8m -q -r -i prompt.in -p "> " -o $$tmp/prompt.out $$tmp/prompt.bin 2> $$tmp/prompt.log; \
	status=$$?; \
	if [ $$status -ne 0 ] || ! cmp -s prompt.expect $$tmp/prompt.out; then \
		cat $$tmp/prompt.log; \
		echo "FAILED: -p (status $$status; prompt.out differs from prompt.expect)"; \
		exit 1; \
	fi; \
	echo "passed: -p (a line of the input at each prompt)"; \
	./asc_reftrace_8m -q -r -i prompt.in $$tmp/prompt.bin 2> $$tmp/prompt.log; \
	status=$$?; \
	if [ $$status -ne 1 ]; then \
		echo "FAILED: prompt without -p (status $$status, expected 1: the program must find the lines that came before their prompt)"; \
		exit 1; \
	fi; \
	echo "passed: prompt without -p (the program finds the lines that came before their prompt, status 1)"; \
	$(ASA) window.s $$tmp/window.bin || exit 1; \
	./asc_reftrace_8m -q -r -j 0x80800018,0x8080000c $$tmp/window.bin > $$tmp/window.count; \
	status=$$?; \
	if [ $$status -ne 0 ] || [ "$$(cat $$tmp/window.count)" != "window 4 4" ]; then \
		echo "FAILED: -j (status $$status, '$$(cat $$tmp/window.count)' and not 'window 4 4')"; \
		exit 1; \
	fi; \
	echo "passed: -j ($$(cat $$tmp/window.count))"; \
	./asc_reftrace_8m -q -r -j 0x80800018,0x0 $$tmp/window.bin > $$tmp/window.count; \
	status=$$?; \
	if [ $$status -ne 0 ] || [ -s $$tmp/window.count ]; then \
		echo "FAILED: -j without a return (status $$status, '$$(cat $$tmp/window.count)' and not nothing)"; \
		exit 1; \
	fi; \
	echo "passed: -j without a return (no count)"

.PHONY: clean
clean:
	rm -rf asc_reftrace asc_reftrace.dSYM asc_reftrace_8m asc_reftrace_8m.dSYM asc_reftrace_tang asc_reftrace_tang.dSYM "$(BUILD_DIR)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
