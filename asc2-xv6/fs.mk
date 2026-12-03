# The disk of xv6: the program that makes the image of the file system, and
# the checks of the image and of the disk driver.
#
# The Makefile of this directory includes this file below its first target
# and names the files of the disk in `FS_FILES`. `make -f fs.mk fs-check`
# runs the checks without the rest of xv6.

# `make -f fs.mk` runs this file without the Makefile of the directory and its
# check, so the folders of this file are checked here too, under names of
# its own. Each of these stands before a "/" in a path of this file, mostly
# outside quotes: an empty one would make the path start at the root, and a
# space, a quote or a character such as "[" or "$" would split it, match other
# files or break the command. A value given on the command line (or by the
# environment under make -e) is refused here, before any $(shell), include or
# nested make below can use it, unless it names a variable set further down;
# all of them are checked again at the end, once set
FS_FOLDER_VARIABLES=BUILD_DIR FSTEST_C_DIR FSTEST_DIR TCC_DIR
FS_FOLDER_SPECIALS:=* ? [ ] ' " \ ; & | < > ( ) { } ! ~ ` $$ \#
FS_FOLDER_CHECK=$(if $(filter-out 1,$(words $($(1)))),$(error $(1) is empty or has a space, which would make a path start at the root or split it: nothing was done))$(if $(filter-out "$(strip $($(1)))","$($(1))"),$(error $(1) has a space around it, which would split a path: nothing was done))$(foreach c,$(FS_FOLDER_SPECIALS),$(if $(findstring $(c),$($(1))),$(error $(1) has the character $(c), which the shell would not take as it is: nothing was done)))
$(foreach v,$(FS_FOLDER_VARIABLES),$(if $(findstring command line,$(origin $(v)))$(if $(findstring e,$(firstword $(filter-out --% %=%,$(MAKEFLAGS)))),$(findstring environment,$(origin $(v)))),$(if $(findstring $$,$(value $(v))),,$(call FS_FOLDER_CHECK,$(v)))))

BUILD_DIR?=build
ASA?=../asc2-assembler/asa
TCC_DIR?=../asc2-tcc
TCC?=$(TCC_DIR)/build/tcc
LIBTCC1?=$(TCC_DIR)/build/libtcc1.a
ELF2FW?=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE?=../asc2-tools/reftrace/asc_reftrace

MKFS=$(BUILD_DIR)/mkfs
FSTEST_DIR=$(BUILD_DIR)/fstest

# The directory of one run of the checks, which the run makes under
# `build/tmp` and removes when it ends; the shell's own variable, so the
# command line cannot set it (an empty one would put the files at the root)
override FSTEST_RUN_DIR=$$run

# The start-up code, the console, and the printing of the C tests of the bare machine
FSTEST_C_DIR=../asc2-tests/c

# The addresses of a firmware image: the code in the boot ROM, the variables in RAM
FSTEST_LDFLAGS=-nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000

# The driver test runs about 19 million instructions: it copies each of the 1000 blocks twice, byte by byte
FSTEST_MAX_RETIRED=100000000

$(MKFS): mkfs.c types.h fs.h stat.h param.h
	@mkdir -p $(BUILD_DIR)
	$(CC) -Werror -Wall -o $@ mkfs.c

# The disk: a file system with the files of `FS_FILES` in its root
# directory, each under the last part of its path
$(BUILD_DIR)/fs.img: $(MKFS) $(FS_FILES)
	$(MKFS) $@ $(FS_FILES)

# The tools that xv6 and the checks need; the checks run on the runner of
# 8 MB when the Makefile includes this file. The files made with a tool
# name it as a prerequisite, so that a new tool makes them new. Each tool
# is made after `fs-tools`, whose Makefiles have brought it up to date, and
# its time is read then.
.PHONY: fs-tools
fs-tools:
	@$(MAKE) -C ../asc2-assembler all
	@$(MAKE) -C $(TCC_DIR) all
	@$(MAKE) -C ../asc2-tools/elf2fw all
	@$(MAKE) -C ../asc2-tools/reftrace all

$(ASA) $(TCC) $(LIBTCC1) $(ELF2FW): fs-tools
	@:

$(FSTEST_DIR)/fscheck: fstest/fscheck.c types.h fs.h stat.h param.h
	@mkdir -p $(FSTEST_DIR)
	$(CC) -Werror -Wall -I . -o $@ fstest/fscheck.c

# The files of the fixture meet the edges of the format (`fs.h`): no block,
# a part of a block, one block, the 12 blocks that the inode itself names,
# one byte more, which needs the block of addresses, and the largest file,
# 140 blocks. A line of `_largest` is its number in 16 bytes, so every block
# differs from every other. `_largest` loses its underscore on the disk, and
# `fourteen_chars` has the longest name.
override FSTEST_FILES_DIR=$(FSTEST_RUN_DIR)/files
FSTEST_FIXTURE=$(addprefix $(FSTEST_FILES_DIR)/,empty hello block direct indirect _largest fourteen_chars)

# The files that a root directory of exactly one block has: 30 beside its two names of itself
FSTEST_MANY=01 02 03 04 05 06 07 08 09 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30
FSTEST_MANY_FILES=$(addprefix $(FSTEST_FILES_DIR)/many/,$(FSTEST_MANY))

# $(call FSTEST_REFUSED,name,text,files): `mkfs` must refuse to make an image of
# the files $(3) and say $(2)
define FSTEST_REFUSED
	if $(MKFS) $(FSTEST_RUN_DIR)/refused.img $(3) > $(FSTEST_RUN_DIR)/refused.log 2>&1; then \
		echo "FAILED: fs/$(1) (mkfs made an image)"; \
		exit 1; \
	fi; \
	if ! grep -q $(2) $(FSTEST_RUN_DIR)/refused.log; then \
		cat $(FSTEST_RUN_DIR)/refused.log; \
		echo "FAILED: fs/$(1) (mkfs did not say: "$(2)")"; \
		exit 1; \
	fi; \
	echo "passed: fs/$(1)"
endef

# `mkfs` makes an image of the fixture, and `fscheck` reads it back: each
# file through its inode, each block against the free bit map. Then `mkfs`
# must refuse what the format cannot hold, two files of one name and a file
# named `.` or `..` once its underscore is gone, and a run that fails must
# leave the image that it would replace as it was. An input may have the
# name of the output with `.new` after it, and the output may have a name of
# 250 bytes, five short of the longest a directory holds.
define FSTEST_IMAGE
	mkdir -p $(FSTEST_FILES_DIR)/many $(FSTEST_FILES_DIR)/full $(FSTEST_FILES_DIR)/other && \
	awk 'BEGIN { for (i = 0; i < 4481; i++) printf "%015d\n", i }' > $(FSTEST_FILES_DIR)/toolarge.lines && \
	head -c 0 $(FSTEST_FILES_DIR)/toolarge.lines > $(FSTEST_FILES_DIR)/empty && \
	echo "hello, disk" > $(FSTEST_FILES_DIR)/hello && \
	head -c 512 $(FSTEST_FILES_DIR)/toolarge.lines > $(FSTEST_FILES_DIR)/block && \
	head -c 6144 $(FSTEST_FILES_DIR)/toolarge.lines > $(FSTEST_FILES_DIR)/direct && \
	head -c 6145 $(FSTEST_FILES_DIR)/toolarge.lines > $(FSTEST_FILES_DIR)/indirect && \
	head -c 71680 $(FSTEST_FILES_DIR)/toolarge.lines > $(FSTEST_FILES_DIR)/_largest && \
	head -c 71681 $(FSTEST_FILES_DIR)/toolarge.lines > $(FSTEST_FILES_DIR)/toolarge && \
	echo "a name of 14 characters" > $(FSTEST_FILES_DIR)/fourteen_chars && \
	echo "a name of 15 characters" > $(FSTEST_FILES_DIR)/fifteen_chars15 && \
	echo "the name of _largest without its underscore" > $(FSTEST_FILES_DIR)/other/largest && \
	echo "the name of the root" > $(FSTEST_FILES_DIR)/_. && \
	echo "the name of its parent" > $(FSTEST_FILES_DIR)/_.. && \
	for n in 1 2 3 4 5 6 7; do cp $(FSTEST_FILES_DIR)/_largest $(FSTEST_FILES_DIR)/full/largest$$n || exit 1; done && \
	for name in $(FSTEST_MANY); do echo "file $$name" > $(FSTEST_FILES_DIR)/many/$$name || exit 1; done || exit 1; \
	$(MKFS) $(FSTEST_RUN_DIR)/fs.img $(FSTEST_FIXTURE) > $(FSTEST_RUN_DIR)/mkfs.log || exit 1; \
	$(FSTEST_DIR)/fscheck $(FSTEST_RUN_DIR)/fs.img $(FSTEST_FIXTURE) || exit 1; \
	echo "passed: fs/fixture"; \
	$(MKFS) $(FSTEST_RUN_DIR)/many.img $(FSTEST_MANY_FILES) > $(FSTEST_RUN_DIR)/mkfs.log || exit 1; \
	$(FSTEST_DIR)/fscheck $(FSTEST_RUN_DIR)/many.img $(FSTEST_MANY_FILES) > $(FSTEST_RUN_DIR)/many.log || exit 1; \
	tail -n 1 $(FSTEST_RUN_DIR)/many.log; \
	echo "passed: fs/many"; \
	$(call FSTEST_REFUSED,toolarge,"larger than the largest file",$(FSTEST_FILES_DIR)/toolarge); \
	$(call FSTEST_REFUSED,longname,"the name must have 1 to 14 characters",$(FSTEST_FILES_DIR)/fifteen_chars15); \
	$(call FSTEST_REFUSED,full,"the files do not fit",$(foreach n,1 2 3 4 5 6 7,$(FSTEST_FILES_DIR)/full/largest$(n))); \
	$(call FSTEST_REFUSED,duplicate,"two files have the name largest",$(FSTEST_FILES_DIR)/_largest $(FSTEST_FILES_DIR)/other/largest); \
	$(call FSTEST_REFUSED,dot,"the root has the name .",$(FSTEST_FILES_DIR)/_.); \
	$(call FSTEST_REFUSED,dotdot,"the root has the name ..",$(FSTEST_FILES_DIR)/_..); \
	cp $(FSTEST_RUN_DIR)/fs.img $(FSTEST_RUN_DIR)/kept.img || exit 1; \
	if $(MKFS) $(FSTEST_RUN_DIR)/kept.img $(FSTEST_FILES_DIR)/hello $(FSTEST_FILES_DIR)/missing > $(FSTEST_RUN_DIR)/kept.log 2>&1; then \
		echo "FAILED: fs/kept (mkfs made an image of a missing file)"; \
		exit 1; \
	fi; \
	if ! cmp -s $(FSTEST_RUN_DIR)/fs.img $(FSTEST_RUN_DIR)/kept.img || ls $(FSTEST_RUN_DIR) | grep -q '^mkfs\.[A-Za-z0-9]\{6\}$$'; then \
		echo "FAILED: fs/kept (mkfs did not leave the old image as it was)"; \
		exit 1; \
	fi; \
	echo "passed: fs/kept"; \
	cp $(FSTEST_FILES_DIR)/hello $(FSTEST_RUN_DIR)/input.img.new || exit 1; \
	$(MKFS) $(FSTEST_RUN_DIR)/input.img $(FSTEST_RUN_DIR)/input.img.new > $(FSTEST_RUN_DIR)/mkfs.log || exit 1; \
	if ! cmp -s $(FSTEST_FILES_DIR)/hello $(FSTEST_RUN_DIR)/input.img.new; then \
		echo "FAILED: fs/input (mkfs changed its input input.img.new)"; \
		exit 1; \
	fi; \
	$(FSTEST_DIR)/fscheck $(FSTEST_RUN_DIR)/input.img $(FSTEST_RUN_DIR)/input.img.new > $(FSTEST_RUN_DIR)/input.log || exit 1; \
	echo "passed: fs/input"; \
	longout=$(FSTEST_RUN_DIR)/$$(printf '%0246d' 0 | tr 0 x).img; \
	$(MKFS) $$longout $(FSTEST_FIXTURE) > $(FSTEST_RUN_DIR)/mkfs.log || exit 1; \
	$(FSTEST_DIR)/fscheck $$longout $(FSTEST_FIXTURE) > $(FSTEST_RUN_DIR)/longout.log || exit 1; \
	echo "passed: fs/longout"
endef

# The numbers of the disk's registers in `ide.c` repeat those of `asc.h`.
# The two are compiled together, and the compiler refuses a name that has
# two values.
$(FSTEST_DIR)/ide.checked: ide.c ../asc2-emulated/asc.h
	@mkdir -p $(FSTEST_DIR)
	sed -n '/^#define RP_/p' ide.c | $(CC) -std=c11 -fsyntax-only -Werror -x c -include ../asc2-emulated/asc.h -
	@touch $@

# The driver is compiled as the kernel compiles it
$(FSTEST_DIR)/ide.o: ide.c types.h defs.h param.h memlayout.h spinlock.h sleeplock.h fs.h buf.h $(TCC)
	@mkdir -p $(FSTEST_DIR)
	$(TCC) -c -o $@ ide.c

$(FSTEST_DIR)/idetest.o: fstest/idetest.c types.h defs.h param.h spinlock.h sleeplock.h fs.h buf.h $(FSTEST_C_DIR)/out.h $(TCC)
	@mkdir -p $(FSTEST_DIR)
	$(TCC) -I . -I $(FSTEST_C_DIR) -c -o $@ fstest/idetest.c

$(FSTEST_DIR)/out.o: $(FSTEST_C_DIR)/out.c $(FSTEST_C_DIR)/out.h $(TCC)
	@mkdir -p $(FSTEST_DIR)
	$(TCC) -c -o $@ $(FSTEST_C_DIR)/out.c

$(FSTEST_DIR)/halt.o: fstest/halt.s $(ASA)
	@mkdir -p $(FSTEST_DIR)
	$(ASA) -c $< $@

$(addprefix $(FSTEST_DIR)/,start.o console.o): $(FSTEST_DIR)/%.o: $(FSTEST_C_DIR)/%.s $(ASA)
	@mkdir -p $(FSTEST_DIR)
	$(ASA) -c $< $@

# The start-up code goes first: the CPU starts at the first instruction of the image
$(FSTEST_DIR)/idetest.bin: $(addprefix $(FSTEST_DIR)/,start.o idetest.o ide.o halt.o out.o console.o) $(TCC) $(LIBTCC1) $(ELF2FW)
	$(TCC) $(FSTEST_LDFLAGS) -o $(FSTEST_DIR)/idetest.elf $(filter %.o,$^) $(LIBTCC1)
	$(ELF2FW) $(FSTEST_DIR)/idetest.elf $@

# The driver alone on the emulator, with the image of the fixture as its
# disk: `fstest/idetest.c` swaps the halves of the disk through `iderw`, and
# the disk that the run leaves must be the image with its halves swapped.
# On a disk one sector shorter than the file system the driver must refuse
# to work.
define FSTEST_DRIVER
	$(REFTRACE) -q -r -c -n $(FSTEST_MAX_RETIRED) -d $(FSTEST_RUN_DIR)/fs.img -s $(FSTEST_RUN_DIR)/idetest.img \
	  -o $(FSTEST_RUN_DIR)/idetest.out $(FSTEST_DIR)/idetest.bin > $(FSTEST_RUN_DIR)/idetest.count 2> $(FSTEST_RUN_DIR)/idetest.log; \
	status=$$?; \
	if [ $$status -ne 0 ] || ! cmp -s fstest/idetest.expect $(FSTEST_RUN_DIR)/idetest.out; then \
		cat $(FSTEST_RUN_DIR)/idetest.log $(FSTEST_RUN_DIR)/idetest.out; \
		echo "FAILED: fs/idetest (status $$status)"; \
		exit 1; \
	fi; \
	half=$$(($$(wc -c < $(FSTEST_RUN_DIR)/fs.img) / 2)); \
	{ tail -c $$half $(FSTEST_RUN_DIR)/fs.img; head -c $$half $(FSTEST_RUN_DIR)/fs.img; } > $(FSTEST_RUN_DIR)/swapped.img; \
	if ! cmp $(FSTEST_RUN_DIR)/swapped.img $(FSTEST_RUN_DIR)/idetest.img; then \
		echo "FAILED: fs/idetest (the disk is not the image with its halves swapped)"; \
		exit 1; \
	fi; \
	echo "passed: fs/idetest ($$(cat $(FSTEST_RUN_DIR)/idetest.count))"; \
	size=$$(wc -c < $(FSTEST_RUN_DIR)/fs.img); \
	head -c $$((size - 4096)) $(FSTEST_RUN_DIR)/fs.img > $(FSTEST_RUN_DIR)/short.img; \
	$(REFTRACE) -q -r -n $(FSTEST_MAX_RETIRED) -d $(FSTEST_RUN_DIR)/short.img \
	  -o $(FSTEST_RUN_DIR)/short.out $(FSTEST_DIR)/idetest.bin 2> $(FSTEST_RUN_DIR)/short.log; \
	status=$$?; \
	if [ $$status -ne 1 ] || ! cmp -s fstest/idetest.short.expect $(FSTEST_RUN_DIR)/short.out; then \
		cat $(FSTEST_RUN_DIR)/short.log $(FSTEST_RUN_DIR)/short.out; \
		echo "FAILED: fs/idetest-short (status $$status)"; \
		exit 1; \
	fi; \
	echo "passed: fs/idetest-short"
endef

# The checks of the image, then those of the driver, in a directory of
# their own that the shell removes as it leaves, whether a check fails, a
# signal stops it, or all pass
.PHONY: fs-check
fs-check: $(MKFS) $(FSTEST_DIR)/fscheck $(FSTEST_DIR)/ide.checked $(FSTEST_DIR)/idetest.bin
	@mkdir -p $(BUILD_DIR)/tmp && run=$$(mktemp -d $(BUILD_DIR)/tmp/fs-check.XXXXXX) || exit 1; \
	trap 'rm -rf "$$run"' EXIT; \
	trap 'exit 1' HUP INT TERM; \
	$(FSTEST_IMAGE); \
	$(FSTEST_DRIVER)

# The folders of this file listed above, now that all of them are set
$(foreach v,$(FS_FOLDER_VARIABLES),$(call FS_FOLDER_CHECK,$(v)))
