# The suite of Linux with the MMU: the kernel of `../../asc2-linux` from
# `alm_defconfig`, with the BusyBox root of its `rootfs/` in its initramfs,
# booted from a disk by the loader of `boot/` on the machine with 8 MB of
# RAM. The disk holds the root's ext2 image too, as its first partition,
# which `rcS` mounts on /mnt.
#
# * `boot`: the run ends with success at the shell's first prompt and prints
#   the number of instructions up to there. No line of the start may say
#   `failed`, as a mount of `rcS` does when it is refused.
# * `session1`: the lines of `session1.in` are typed at the shell's
#   prompts. The shell lists the root, runs `ps` without the kernel's
#   threads and `free`, a pipe of three programs, and a loop that starts
#   `/bin/true` until it has succeeded 200 times or failed once. It runs
#   three programs of musl on the disk: `/mnt/process`, which checks `fork`,
#   the growth of the heap and the stack and the signal of a bad address;
#   `/mnt/array`, which checks that the array of the dot products is each
#   process's own across a switch, a signal handler, `fork` and `exec`; and
#   `/mnt/digits` of `../../asc2-nn`, the recognizer in the array form, of which the session
#   keeps the line of the count. It writes a file to /mnt and reboots the
#   machine. The run ends at the
#   kernel's line of the reboot, and the disk as the run leaves it is saved.
# * `session2`: boots the saved disk, reads the file back with the lines of
#   `session2.in` and halts the machine.
#
# `all` makes the three runs. Each of the four targets makes its disks and
# their copy of the ext2 image in a new directory of `build/tmp` here, and
# removes it however its runs end, so that two makes at once share no
# scratch. A run keeps its disk in memory, so the disk that `session1`
# boots stays as it was made.
#
# `board-disk` writes `build/board-disk.img`, the disk of the same kernel
# and the three programs of `session1` for the flash of the bridge, and
# prints its number of sectors, the `DISK_SECS` that the bridge's firmware
# must be built with. Its partition is an ext2 image of 224 KB that holds
# only the programs, right after the kernel. `board-session1` runs `session1` from that disk
# on the machine of the Tang Nano 20K, the board's own.
#
# The console of each run from the first prompt on must be the lines of
# `sessionN.expect`, with every number but those of the lines that begin
# with "= " written N, the names of months M and runs of spaces squeezed:
# PIDs, sizes, dates and the counts of `free` differ from build to build.
# The kernel must report no fault of its own on either console. A run stops
# on the last byte of its last line, so its newline is added.

FOLDER_VARIABLES=BOARD_PROGS BUILD_DIR LINUX_DIR NN_DIR OUT REFTRACE_DIR \
  ROOTFS RUN_DIR SRC SYSROOT TESTS_C TMP_ROOT UAPI
include ../../folders.mk

LINUX_DIR=$(abspath ../../asc2-linux)
# The release of `../../asc2-linux/Makefile`
VERSION=6.18.65
SRC=$(LINUX_DIR)/build/linux-$(VERSION)
LLVM=$(abspath ../../asc2-llvm/build/bin)/
HOSTTOOLS=HOSTCC=gcc HOSTCXX=g++ HOSTLD=ld HOSTAR=ar
KMAKE=$(MAKE) -C $(SRC) ARCH=alm LLVM=$(LLVM) $(HOSTTOOLS)

BUILD_DIR=$(abspath build)
# abspath takes a path with a space as two names, and the recipes would split it
ifneq ($(words $(BUILD_DIR)),1)
$(error BUILD_DIR is empty or has a space, or the path of the clone has a space: nothing was done)
endif
ifneq "$(BUILD_DIR)" "$(strip $(BUILD_DIR))"
$(error BUILD_DIR has a space around it, which would split the paths of the recipes: nothing was done)
endif
OUT=$(BUILD_DIR)/kernel
IMAGE=$(OUT)/arch/alm/boot/Image
ROOTFS=$(LINUX_DIR)/rootfs/build
LIST=$(ROOTFS)/initramfs.list
LOADER=$(LINUX_DIR)/boot/build/loader.bin
SYSROOT=$(abspath ../../asc2-musl)/build/sysroot
UAPI=$(LINUX_DIR)/rootfs/build/uapi
PROCESS=$(BUILD_DIR)/process
ARRAY=$(BUILD_DIR)/array
DIGITS=$(BUILD_DIR)/digits
NN_DIR=$(abspath ../../asc2-nn)
TESTS_C=$(abspath ../c)
# digits and the layers of the recognizer, with the output of the C suite
DIGITS_SRCS=$(NN_DIR)/digits/digits.c $(NN_DIR)/model/weights.c \
	$(patsubst %,$(NN_DIR)/%.c,dense conv act pool argmax) \
	$(TESTS_C)/out.c $(TESTS_C)/host.c
REFTRACE_DIR=../../asc2-tools/reftrace
REFTRACE_8M=$(REFTRACE_DIR)/asc_reftrace_8m
REFTRACE_TANG=$(REFTRACE_DIR)/asc_reftrace_tang
# The machine of the runs of `run` below, the directory of their consoles
# and, for another machine than the suite's, the words after a run's name
RUNNER=$(REFTRACE_8M)
RUN_DIR=$(BUILD_DIR)
ON=
TMP_ROOT=$(BUILD_DIR)/tmp
# The free blocks of the board's file system into `free`, by dumpe2fs: a call
# that fails, a count that is not a number, and one under BOARD_FS_FREE or too
# big for the shell's test, stop the recipe
BOARD_FREE=info=$$(dumpe2fs -h $(BOARD_EXT2) 2> /dev/null) || { echo "FAILED: linux-mmu/board-disk (dumpe2fs could not read $(BOARD_EXT2))"; exit 1; }; \
	free=$$(printf '%s\n' "$$info" | sed -n 's/^Free blocks: *//p'); \
	case "$$free" in ''|*[!0-9]*) echo "FAILED: linux-mmu/board-disk (dumpe2fs gave '$$free' as the free blocks of $(BOARD_EXT2), not a number)"; exit 1;; esac; \
	[ "$$free" -ge $(BOARD_FS_FREE) ] 2> /dev/null || { echo "FAILED: linux-mmu/board-disk ('$$free' blocks free in the file system, by dumpe2fs, not $(BOARD_FS_FREE) or more)"; exit 1; }
# The scratch of the runs is made with the path unquoted, as BUILD_DIR is
ifneq ($(words $(TMP_ROOT)),1)
$(error TMP_ROOT is empty or has a space, which the recipes would split: nothing was done)
endif
ifneq "$(TMP_ROOT)" "$(strip $(TMP_ROOT))"
$(error TMP_ROOT has a space around it, which would split the paths of the recipes: nothing was done)
endif
# The directory of the disks, which `scratch` below gives
TMP=
DISK=$(TMP)/disk.img
SAVED=$(TMP)/disk2.img

# The kernel is linked to run at this address, and its first word is its
# first instruction.
KERNEL_ADDR=0x00030000
# The shell's prompt, "# " of `/etc/profile`: the space keeps it from
# matching the "#1" of the kernel's version line.
EMPTY=
PROMPT=\# $(EMPTY)
REBOOT=reboot: Restarting system
HALT=reboot: System halted
BAD=Bad page|BUG|Oops|Unable to handle|Kernel panic
MAX_RETIRED=40000000000
SECTOR=4096

# What every line of a console goes through before the comparison.
MASK=sed -e '/^= /b' -e 's/[0-9][0-9]*/N/g' -e 's/  */ /g' \
	-e 's/ [JFMASOND][a-z][a-z] N / M N /'

# scratch GOALS: makes GOALS in a make of its own with TMP a new directory
# of TMP_ROOT, which goes whether the make passes, fails or is stopped.
define scratch
	@mkdir -p $(TMP_ROOT); \
	tmp=$$(mktemp -d $(TMP_ROOT)/linux-mmu.XXXXXX) || exit 1; \
	trap 'rm -rf "$$tmp"' EXIT; trap 'exit 1' HUP INT TERM; \
	$(MAKE) --no-print-directory TMP=$$tmp $(1)
endef

.PHONY: all boot session1 session2
all:
	$(call scratch,run-boot run-session2)

boot:
	$(call scratch,run-boot)

session1:
	$(call scratch,run-session1)

session2:
	$(call scratch,run-session2)

# The tree and the root. Each make knows what it has built.
.PHONY: user
user:
	$(MAKE) -C $(LINUX_DIR) tree
	$(MAKE) -C $(LINUX_DIR)/rootfs all

$(OUT)/.config: $(SRC)/.copied $(LIST)
	$(KMAKE) O=$(OUT) alm_defconfig
	$(SRC)/scripts/config --file $@ --set-str INITRAMFS_SOURCE $(LIST) --enable EXT2_FS
	$(KMAKE) O=$(OUT) olddefconfig

# The kernel's own Makefile knows what is out of date, the initramfs too.
.PHONY: kernel
kernel: user
	$(MAKE) $(OUT)/.config
	$(KMAKE) O=$(OUT) Image

# The programs of musl in the session, built and linked as BusyBox is,
# after the root, which builds musl and the kernel's headers. The headers of
# clang give `alm_array.h`. Their mode is set, as the root's are, and not
# left to the umask.
MUSL_CC=$(LLVM)clang --target=alm -fhosted -nostdinc -isystem $(SYSROOT)/include \
	-isystem $(UAPI)/include -isystem $(LLVM)../lib/clang/23/include \
	-D__linux__ -D__unix__ -O2 -Wl,--image-base=0x00400000 \
	$(SYSROOT)/lib/crt1.o $(SYSROOT)/lib/crti.o -L$(SYSROOT)/lib
MUSL_LIBS=-lc $(SYSROOT)/lib/crtn.o

$(PROCESS): process.c user
	mkdir -p $(BUILD_DIR)
	$(MUSL_CC) -o $@ process.c $(MUSL_LIBS)
	chmod 755 $@

$(ARRAY): array.c user
	mkdir -p $(BUILD_DIR)
	$(MUSL_CC) -o $@ array.c $(MUSL_LIBS)
	chmod 755 $@

$(DIGITS): $(DIGITS_SRCS) user
	mkdir -p $(BUILD_DIR)
	$(MUSL_CC) -DALM_ARRAY -I$(NN_DIR) -I$(NN_DIR)/model -I$(TESTS_C) \
	  -o $@ $(DIGITS_SRCS) $(MUSL_LIBS)
	chmod 755 $@

# The kernel boots quietly, so that its messages do not mix with the
# shell's lines. The partition is a copy of the root's ext2 image with the
# programs in its top directory, /mnt/process and so on once `rcS` has
# mounted it.
.PHONY: $(DISK)
$(DISK): kernel $(PROCESS) $(ARRAY) $(DIGITS)
	$(if $(TMP),,$(error Invalid TMP: make all, boot, session1 or session2))
	$(MAKE) -C $(LINUX_DIR)/boot all
	$(MAKE) -C $(REFTRACE_DIR) asc_reftrace_8m
	mkdir -p $(TMP)
	cp $(ROOTFS)/rootfs.ext2 $(TMP)/rootfs.ext2
	@# each program is read back, since debugfs can fail a write and still end well, into a file removed
	@# just before, since TMP may be one an earlier run left and a dump that finds nothing leaves its file
	@for p in $(PROCESS):process $(ARRAY):array $(DIGITS):digits; do \
		src=$${p%:*}; name=$${p##*:}; \
		debugfs -w -R "write $$src $$name" $(TMP)/rootfs.ext2 > /dev/null || exit 1; \
		rm -f "$(TMP)/$$name.back"; \
		[ ! -e $(TMP)/$$name.back ] && [ ! -L $(TMP)/$$name.back ] || { echo "FAILED: linux-mmu (the old read-back $(TMP)/$$name.back could not be removed)"; exit 1; }; \
		debugfs -R "dump $$name $(TMP)/$$name.back" $(TMP)/rootfs.ext2 > /dev/null 2>&1 || { echo "FAILED: linux-mmu (debugfs could not read $$name back)"; exit 1; }; \
		cmp -s $$src $(TMP)/$$name.back || { echo "FAILED: linux-mmu ($$name is not in the file system as it was written: debugfs can fail a write and end well)"; exit 1; }; \
	done
	sh $(LINUX_DIR)/boot/mkdisk.sh $(IMAGE) $(KERNEL_ADDR) $(KERNEL_ADDR) "quiet" $@
	sh $(LINUX_DIR)/rootfs/mkpart.sh $@ $(TMP)/rootfs.ext2

# run NAME DISK UNTIL [OPTIONS]: types NAME.in at the prompts of RUNNER
# booted from DISK until the line UNTIL, and compares the console with
# NAME.expect.
define run
	@$(RUNNER) -q -c -n $(MAX_RETIRED) -u "$(3)" -i $(1).in -p "$(PROMPT)" \
	  -d $(2) $(4) -o $(RUN_DIR)/$(1).out $(LOADER) > $(RUN_DIR)/$(1).count; \
	status=$$?; \
	if [ $$status -ne 0 ]; then \
		tail -n 20 $(RUN_DIR)/$(1).out; echo; \
		echo "FAILED: linux-mmu/$(1)$(ON) (status $$status, no '$(3)' on the console)"; \
		exit 1; \
	fi; \
	if grep -E -q '$(BAD)' $(RUN_DIR)/$(1).out; then \
		echo "FAILED: linux-mmu/$(1)$(ON) (the kernel has reported a fault of its own)"; \
		exit 1; \
	fi; \
	{ tr -d '\r' < $(RUN_DIR)/$(1).out; echo; } | sed -n '/^# /,$$p' | \
	  $(MASK) > $(RUN_DIR)/$(1).lines; \
	if ! diff -u $(1).expect $(RUN_DIR)/$(1).lines; then \
		echo "FAILED: linux-mmu/$(1)$(ON) (the console output differs)"; \
		exit 1; \
	fi; \
	echo "passed: linux-mmu/$(1)$(ON) ('$(3)' after $$(sed -n 's/^retired //p' $(RUN_DIR)/$(1).count) instructions)"
endef

.PHONY: run-boot
run-boot: $(DISK)
	@$(REFTRACE_8M) -q -c -n $(MAX_RETIRED) -u "$(PROMPT)" -d $(DISK) \
	  -o $(BUILD_DIR)/boot.out $(LOADER) > $(BUILD_DIR)/boot.count; \
	status=$$?; \
	if [ $$status -ne 0 ]; then \
		tail -n 20 $(BUILD_DIR)/boot.out; echo; \
		echo "FAILED: linux-mmu/boot (status $$status, no prompt on the console)"; \
		exit 1; \
	fi; \
	if grep -E -q '$(BAD)' $(BUILD_DIR)/boot.out; then \
		echo "FAILED: linux-mmu/boot (the kernel has reported a fault of its own)"; \
		exit 1; \
	fi; \
	if grep -q 'failed' $(BUILD_DIR)/boot.out; then \
		grep 'failed' $(BUILD_DIR)/boot.out | head -n 5; \
		echo "FAILED: linux-mmu/boot (a line of the start says 'failed')"; \
		exit 1; \
	fi; \
	echo "passed: linux-mmu/boot (the shell's prompt after $$(sed -n 's/^retired //p' $(BUILD_DIR)/boot.count) instructions)"

.PHONY: run-session1
run-session1: $(DISK)
	$(call run,session1,$(DISK),$(REBOOT),-s $(SAVED))

.PHONY: run-session2
run-session2: run-session1
	$(call run,session2,$(SAVED),$(HALT))

# The disk of the board. The flash of a Waveshare RP2350-Tiny has 1024
# sectors; below the disk the bridge keeps a program in 68 and its note in
# one, and its firmware lies at the bottom. The bench ran Linux from a disk
# of 920 sectors, which left the firmware 35, so a disk of more is refused.
# The partition holds the programs without their symbols, of no use on the
# board, and must keep BOARD_FS_FREE blocks free for the file that
# `session1` writes and `session2` reads; a file system with fewer is
# refused. It never grows, so it keeps no blocks for a resize. Its size is
# the least that mke2fs makes with blocks of 4 KB, 56 blocks. The disk is
# written beside its place and moved there once it fits. Each run of make
# builds in a folder of its own, named by the number of its process, so two
# builds at once share no file on the way, and the last whole disk to be
# moved into place wins; the folder goes once the disk is moved, and one of
# a build that failed stays in the build until `make clean`. The recipe
# removes the folder whole, so it cannot be named from the command line.
# With BOARD_DISK_OUT, a path, a copy of the disk made in the work folder is
# moved there too, before the disk takes its place in the build, so that a
# target which runs this one takes this build's disk and no other; a folder
# there, or a link to one, is refused, since the disk would be moved into it,
# and so is a folder at BOARD_DISK; both are checked before either is written,
# and BOARD_DISK must be one word. Both copies are made beside their places
# first, each in a new folder of its own that mktemp makes, so no file there
# is overwritten or removed and the two never share a name, even when they
# are one path; a missing or full folder of either stops the recipe before
# either is replaced; only a failed rename after that, or a folder made
# between the check and the move by another process, can leave one replaced
# and not the other. A work or copy folder that cannot be removed at the end
# fails the recipe. Each program is read back out of the file system, since debugfs can
# fail a write and still end well.
BOARD_DISK=$(BUILD_DIR)/board-disk.img
# The runs take the disk's path unquoted, so it gets the check of the folder
# variables: one word, no space around it, none of the characters the shell
# would not take as they are
$(call FOLDER_CHECK,BOARD_DISK)
# BOARD_DISK_OUT, a name the Tang recipe passes on and which may hold any
# character (a quote too), reaches the recipe in its environment, which the
# command line and the environment cannot replace, and is used only inside
# double quotes
override MMU_DISK_OUT=$(BOARD_DISK_OUT)
export MMU_DISK_OUT
# rename(2) alone publishes a disk: mv would put it inside a folder that
# another program has made at the destination meanwhile, and rename fails there
RENAME=perl -e 'rename($$ARGV[0], $$ARGV[1]) or die "$$!\n"' --
override BOARD_WORK:=$(BUILD_DIR)/board-disk.$(shell echo $$PPID)
override BOARD_EXT2=$(BOARD_WORK)/board.ext2
override BOARD_PROGS=$(BOARD_WORK)/progs
override BOARD_NEW=$(BOARD_WORK)/board-disk.img
BOARD_FS_KB=224
BOARD_FS_FREE=4
BOARD_SECS=920

.PHONY: board-disk
board-disk: kernel $(PROCESS) $(ARRAY) $(DIGITS)
	rm -rf "$(BOARD_WORK)"
	mkdir -p "$(BOARD_PROGS)"
	mke2fs -q -t ext2 -b $(SECTOR) -O ^resize_inode -E root_owner=0:0 $(BOARD_EXT2) $(BOARD_FS_KB)K
	@for prog in $(PROCESS) $(ARRAY) $(DIGITS); do \
		name=$${prog##*/}; \
		$(LLVM)llvm-strip -o $(BOARD_PROGS)/$$name $$prog || exit 1; \
		debugfs -w -R "write $(BOARD_PROGS)/$$name $$name" $(BOARD_EXT2) > /dev/null || exit 1; \
		debugfs -R "dump $$name $(BOARD_PROGS)/$$name.back" $(BOARD_EXT2) > /dev/null 2>&1 || { echo "FAILED: linux-mmu/board-disk (debugfs could not read $$name back)"; exit 1; }; \
		cmp -s $(BOARD_PROGS)/$$name $(BOARD_PROGS)/$$name.back || { echo "FAILED: linux-mmu/board-disk ($$name is not in the file system as it was written: debugfs can fail a write and end well)"; exit 1; }; \
	done
	@$(BOARD_FREE)
	sh $(LINUX_DIR)/boot/mkdisk.sh $(IMAGE) $(KERNEL_ADDR) $(KERNEL_ADDR) "quiet" $(BOARD_NEW)
	sh $(LINUX_DIR)/rootfs/mkpart.sh $(BOARD_NEW) $(BOARD_EXT2) 1
	@secs=$$(($$(wc -c < $(BOARD_NEW)) / $(SECTOR))); \
	$(BOARD_FREE); \
	if [ $$secs -gt $(BOARD_SECS) ]; then \
		rm -rf "$(BOARD_WORK)"; \
		echo "FAILED: linux-mmu/board-disk ($$secs sectors, more than $(BOARD_SECS))"; \
		exit 1; \
	fi; \
	[ ! -d "$(BOARD_DISK)" ] || { echo "FAILED: linux-mmu/board-disk ($(BOARD_DISK) is a folder, into which the disk would be moved)"; exit 1; }; \
	[ -z "$${MMU_DISK_OUT}" ] || [ ! -d "$${MMU_DISK_OUT}" ] || { echo "FAILED: linux-mmu/board-disk (BOARD_DISK_OUT=$${MMU_DISK_OUT} is a folder, into which the disk would be moved)"; exit 1; }; \
	new=$$(mktemp -d "$(BOARD_DISK).new.XXXXXX") || { echo "FAILED: linux-mmu/board-disk (no folder could be made beside $(BOARD_DISK), and nothing was replaced)"; exit 1; }; out=; \
	cat $(BOARD_NEW) > "$$new/$${new##*/}" || { rm -rf "$$new"; echo "FAILED: linux-mmu/board-disk (the disk could not be copied beside $(BOARD_DISK), and nothing was replaced)"; exit 1; }; \
	if [ -n "$${MMU_DISK_OUT}" ]; then \
		out=$$(mktemp -d "$${MMU_DISK_OUT}.new.XXXXXX") || { rm -rf "$$new"; echo "FAILED: linux-mmu/board-disk (no folder could be made beside BOARD_DISK_OUT=$${MMU_DISK_OUT}, and nothing was replaced)"; exit 1; }; \
		cat $(BOARD_NEW) > "$$out/$${out##*/}" || { rm -rf "$$new" "$$out"; echo "FAILED: linux-mmu/board-disk (the disk could not be copied beside BOARD_DISK_OUT=$${MMU_DISK_OUT}, and nothing was replaced)"; exit 1; }; \
		$(RENAME) "$$out/$${out##*/}" "$${MMU_DISK_OUT}" || { rm -rf "$$new" "$$out" "$(BOARD_WORK)"; echo "FAILED: linux-mmu/board-disk (the disk could not be moved to BOARD_DISK_OUT=$${MMU_DISK_OUT}, and nothing was replaced)"; exit 1; }; \
	fi; \
	$(RENAME) "$$new/$${new##*/}" "$(BOARD_DISK)" || { rm -rf "$$new" $${out:+"$$out"} "$(BOARD_WORK)"; echo "FAILED: linux-mmu/board-disk (the disk could not be moved to $(BOARD_DISK)$${out:+, after BOARD_DISK_OUT has been replaced})"; exit 1; }; \
	rmdir "$$new" $${out:+"$$out"} && rm -rf "$(BOARD_WORK)" || { echo "FAILED: linux-mmu/board-disk (the disk is in $(BOARD_DISK), but the folders $$new $$out $(BOARD_WORK) could not all be removed)"; exit 1; }; \
	echo "board-disk: $(BOARD_DISK), $$secs sectors, $$(($(BOARD_SECS) - secs)) under $(BOARD_SECS), $$free blocks free in the file system: build the bridge with -DDISK_SECS=$$secs"

# The run keeps its disk in memory, so the disk stays as it was made.
.PHONY: board-session1
board-session1: RUNNER=$(REFTRACE_TANG)
board-session1: RUN_DIR=$(BUILD_DIR)/board
board-session1: ON=$(EMPTY) on asc_reftrace_tang
board-session1: board-disk
	$(MAKE) -C $(LINUX_DIR)/boot all
	$(MAKE) -C $(REFTRACE_DIR) asc_reftrace_tang
	mkdir -p $(RUN_DIR)
	$(call run,session1,$(BOARD_DISK),$(REBOOT))

.PHONY: clean
clean:
	rm -rf build "$(TMP_ROOT)"/linux-mmu.*

# A removal above puts TMP before a "/". TMP is empty in the top make, which
# makes the disks in a make of its own with TMP set (scratch), and the disk's
# recipe refuses an empty TMP; a TMP that is given gets the check of the
# folder variables: one word, no space around it, none of the characters the
# shell would not take as they are
ifneq ($(TMP),)
$(call FOLDER_CHECK,TMP)
endif

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
