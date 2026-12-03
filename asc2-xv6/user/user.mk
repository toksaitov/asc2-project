# The programs of xv6 and their library.
#
# The Makefile of this directory includes this file below its first target,
# before `fs.mk`. It adds the programs to `FS_FILES`, the files of the disk.
# `make user` builds them, and `make user-check` checks them.

USER_DIR=$(BUILD_DIR)/user

USER_PROGRAMS=\
	cat\
	echo\
	forktest\
	grep\
	init\
	kill\
	ln\
	ls\
	mkdir\
	rm\
	sh\
	stressfs\
	usertests\
	wc\
	zombie\

# The library. usys.o goes first: it has `_start`, the first instruction of
# a program.
USER_LIB=$(addprefix $(USER_DIR)/,usys.o ulib.o printf.o umalloc.o)

USER_FILES=$(addprefix $(USER_DIR)/,$(USER_PROGRAMS))
USER_OBJS=$(addsuffix .o,$(USER_FILES)) $(USER_LIB) $(USER_DIR)/usertests_asm.o

FS_FILES+=$(USER_FILES)

.PHONY: user
user: $(USER_FILES)

$(USER_OBJS): user/user.h

# The linker puts a program at 0x00400000, USERBASE of memlayout.h, and
# names `_start` as its entry. The Makefile of this directory makes the
# objects with the compiler and the assembler as prerequisites.
$(filter-out $(USER_DIR)/forktest,$(USER_FILES)): $(USER_DIR)/%: $(USER_LIB) $(USER_DIR)/%.o $(ALM_TOOLS)
	$(ALM_CC) $(PROGRAM_LDFLAGS) -o $@ $(filter %.o,$^) $(ALM_LIB)

# The two steps of usertests that are in assembly
$(USER_DIR)/usertests: $(USER_DIR)/usertests_asm.o

# forktest has less library code linked in: it must be small, so that
# it can fill the process table.
$(USER_DIR)/forktest: $(USER_DIR)/usys.o $(USER_DIR)/ulib.o $(USER_DIR)/forktest.o $(ALM_TOOLS)
	$(ALM_CC) $(PROGRAM_LDFLAGS) -o $@ $(filter %.o,$^) $(ALM_LIB)

.PHONY: user-check
user-check: user-check-usys user-check-elf

# `usys.s` repeats the numbers of `syscall.h`. Each call of `syscall.h`
# must have a function there that loads its number, and no function may
# load another.
.PHONY: user-check-usys
user-check-usys: user/usys.s syscall.h
	@mkdir -p $(USER_DIR)
	@sed -n 's/^#define SYS_\([a-z]*\)  *\([0-9]*\)$$/\1 \2/p' syscall.h | sort > $(USER_DIR)/syscall.numbers
	@awk '/^[a-z]+:$$/ { name = substr($$1, 1, length($$1) - 1) } $$1 == "li" && $$3 == "r0" { print name, $$2 }' user/usys.s | sort > $(USER_DIR)/usys.numbers
	@if ! diff $(USER_DIR)/syscall.numbers $(USER_DIR)/usys.numbers; then \
		echo "FAILED: user/usys (the numbers of usys.s are not those of syscall.h)"; \
		exit 1; \
	fi
	@echo "passed: user/usys"

$(USER_DIR)/elfcheck: user/elfcheck.c types.h param.h fs.h memlayout.h mmu.h elf.h
	@mkdir -p $(USER_DIR)
	$(CC) -Werror -Wall -I . -o $@ user/elfcheck.c

# `elfcheck` asks of every program what `exec` will ask of it. Then it
# must refuse two programs that the kernel must not run, each for its own
# reason: `refused`, `echo` linked at 0, in the pages that no process has,
# and `partial`, whose loaded part holds two of the four bytes of its entry:
# `echo` with the size in the file of its first part, the instructions, cut
# to end there. The numbers of an ELF file for Alm are in intel byte order,
# as od reads them on the computers that build xv6. The two programs and the
# logs of elfcheck are made in a scratch directory under `build/tmp`, removed
# on every exit.
.PHONY: user-check-elf
user-check-elf: $(USER_DIR)/elfcheck $(USER_FILES) $(USER_LIB) $(USER_DIR)/echo.o $(ALM_TOOLS)
	@$(USER_DIR)/elfcheck $(USER_FILES)
	@mkdir -p $(BUILD_DIR)/tmp && tmp=$$(mktemp -d $(BUILD_DIR)/tmp/user-check.XXXXXX) || exit 1; \
	trap 'rm -rf "$$tmp"' EXIT; \
	trap 'exit 1' HUP INT TERM; \
	$(ALM_CC) $(LOW_LDFLAGS) -o $$tmp/refused $(USER_LIB) $(USER_DIR)/echo.o $(ALM_LIB) || exit 1; \
	cp $(USER_DIR)/echo $$tmp/partial || exit 1; \
	entry=$$(od -An -tu4 -j24 -N4 $$tmp/partial); \
	phoff=$$(od -An -tu4 -j28 -N4 $$tmp/partial); \
	vaddr=$$(od -An -tu4 -j$$((phoff + 8)) -N4 $$tmp/partial); \
	n=$$((entry - vaddr + 2)); \
	bytes=$$(printf '\\%03o\\%03o\\%03o\\%03o' $$((n & 255)) $$((n >> 8 & 255)) $$((n >> 16 & 255)) $$((n >> 24 & 255))); \
	printf "$$bytes" | dd of=$$tmp/partial bs=1 seek=$$((phoff + 16)) conv=notrunc 2> /dev/null || exit 1; \
	set -- refused "below USERBASE" partial "is not an instruction"; \
	while [ $$# -gt 0 ]; do \
		file=$$1; reason=$$2; shift 2; \
		if $(USER_DIR)/elfcheck $$tmp/$$file > $$tmp/$$file.log 2>&1; then \
			echo "FAILED: user/$$file (elfcheck passed it)"; \
			exit 1; \
		fi; \
		if ! grep -q "$$reason" $$tmp/$$file.log; then \
			cat $$tmp/$$file.log; \
			echo "FAILED: user/$$file (elfcheck did not say: $$reason)"; \
			exit 1; \
		fi; \
		echo "passed: user/$$file"; \
	done
