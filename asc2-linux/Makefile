# Builds Linux for Alm, the instruction set of the Almurut II SoC. The kernel's
# release is kept as its original archive, outside the repository. The build
# unpacks it, changes the files that all architectures share with the patches
# of `patches/`, in the order of their names, copies the files of `linux/`,
# which mirrors the kernel's paths, into the tree, and builds the kernel with
# the clang and `ld.lld` of `asc2-llvm`, or with the GCC of `asc2-gcc`. A patch
# that names a file of `arch/alm` changes the port's own files and is applied
# after the copy.

FOLDER_VARIABLES=BUSYBOX_OUT BUSYBOX_IMAGE BUSYBOX_DISK ROOTFS BOOT BUILD DIST DRIVERS DRIVERS_OUT ENTRY INIT INIT_OUT \
  KERNELS MMU MMU_BOOT MMU_INIT MMU_OUT MMU_PORT OUT SRC \
  STANDIN
include ../folders.mk

VERSION=6.18.65
TARBALL=linux-$(VERSION).tar.xz
SHA256=c92606f956f09dc50b5a0e2af9e86763fce27ada1647de97f8d1ac8cfc95801d
URL=https://cdn.kernel.org/pub/linux/kernel/v6.x/$(TARBALL)

# `make TOOLCHAIN=gcc` compiles the kernels with the GCC of `asc2-gcc` and
# links them with `ld.lld`, into `build/gcc` instead of `build`.
TOOLCHAIN=clang

BUILD=$(abspath build)
# abspath takes a path with a space as two names, and the recipes would split it
ifneq ($(words $(BUILD)),1)
$(error the path of the clone has a space, which abspath takes as two names: nothing was done)
endif
ifneq "$(BUILD)" "$(strip $(BUILD))"
$(error BUILD has a space around it, which would split the paths of the recipes: nothing was done)
endif
SRC=$(BUILD)/linux-$(VERSION)
KERNELS=$(BUILD)$(if $(filter gcc,$(TOOLCHAIN)),/gcc)
OUT=$(KERNELS)/kernel
IMAGE=$(OUT)/arch/alm/boot/Image

# The build downloads the archive from kernel.org into `build/dist`;
# `make DIST=directory`, or DIST in the environment, takes it from a
# directory that holds it already.
DIST?=$(BUILD)/dist

# The directory of clang, `ld.lld` and the `llvm-` tools, with the slash that
# the kernel's Makefile expects after it.
LLVM=$(abspath ../asc2-llvm/build/bin)/

# The programs that Kbuild runs on the host, such as `fixdep` and `conf`, are
# built by the host's own tools: the clang of `asc2-llvm` compiles for Alm.
HOSTTOOLS=HOSTCC=gcc HOSTCXX=g++ HOSTLD=ld HOSTAR=ar

# With GCC, CROSS_COMPILE names its compiler; the linker and the other tools
# stay those of LLVM, since `asc2-gcc` has none of its own.
GCC=$(abspath ../asc2-gcc/build/install/bin)/alm-elf-
ifeq ($(TOOLCHAIN),gcc)
KTOOLS=CROSS_COMPILE=$(GCC) LD=$(LLVM)ld.lld AR=$(LLVM)llvm-ar \
	NM=$(LLVM)llvm-nm OBJCOPY=$(LLVM)llvm-objcopy \
	OBJDUMP=$(LLVM)llvm-objdump READELF=$(LLVM)llvm-readelf \
	STRIP=$(LLVM)llvm-strip
else
KTOOLS=LLVM=$(LLVM)
endif

KMAKE=$(MAKE) -C $(SRC) ARCH=alm $(KTOOLS) $(HOSTTOOLS)

PORT_PATCHES=$(sort $(shell grep -l '^+++ b/arch/alm/' patches/*.patch))
PATCHES=$(filter-out $(PORT_PATCHES),$(sort $(wildcard patches/*.patch)))
OURS=$(shell find linux -type f)

.PHONY: all
all: $(IMAGE)

# Prints the variables that choose the kernel's tools, for a build that runs
# Kbuild itself, such as `asc2-gcc/test/os/run.sh`.
.PHONY: ktools
ktools:
	@echo $(KTOOLS) $(HOSTTOOLS)

$(DIST)/$(TARBALL):
	mkdir -p $(DIST)
	curl -fL -o $@.part $(URL)
	mv $@.part $@

# The names of the patches and of our files. The file is written again only
# when the names change, and then the tree is made again from the archive: a
# deleted file or patch stays in a tree that is only patched or copied over.
$(BUILD)/sources.list: FORCE
	@mkdir -p $(BUILD)
	@{ printf '%s\n' $(PATCHES) $(PORT_PATCHES); printf '%s\n' $(OURS) | LC_ALL=C sort; } > $@.new
	@if cmp -s $@.new $@; then rm -f $@.new; else mv -f $@.new $@; fi

.PHONY: FORCE
FORCE:

# The marker file is newer than the archive, the patches and the list of the
# names when the tree is unpacked and patched.
$(SRC)/.patched: $(DIST)/$(TARBALL) $(PATCHES) $(BUILD)/sources.list
	rm -rf "$(SRC)"
	mkdir -p $(BUILD)
	(shasum -a 256 $(DIST)/$(TARBALL) 2> /dev/null || sha256sum $(DIST)/$(TARBALL)) | grep -q '^$(SHA256) '
	tar -xJf $(DIST)/$(TARBALL) -C $(BUILD)
	for patch in $(PATCHES); do patch -s -d $(SRC) -p1 < $$patch || exit 1; done
	touch $@

# The marker file is newer than every file of `linux/` when the tree holds
# them all, with the patches of the port's files applied to the fresh copies.
# The copies of the runtime library must be current first.
$(SRC)/.copied: $(SRC)/.patched $(OURS) $(PORT_PATCHES)
	sh tools/copy-lib.sh --check
	cp -R linux/. $(SRC)/
	for patch in $(PORT_PATCHES); do patch -s -d $(SRC) -p1 < $$patch || exit 1; done
	touch $@

# The unpacked tree with the patches and our files, and nothing built.
.PHONY: tree
tree: $(SRC)/.copied

$(OUT)/.config: $(SRC)/.copied
	$(KMAKE) O=$(OUT) alm_nommu_defconfig

# The kernel's own Makefile knows what is out of date.
.PHONY: $(IMAGE)
$(IMAGE): $(OUT)/.config
	$(KMAKE) O=$(OUT) Image

# The kernel of the test of the boot: the same configuration with the
# initramfs of `test/init` built in. Its one program is `/init`, a file in the
# flat format that `asa` assembles whole, header and all, as the text of a
# firmware image; the 12 bytes of the image's header come off, and 256 bytes
# remain, the length that the program's header gives. The program prints a
# line through `/dev/kmsg` and halts the machine.
INIT=$(BUILD)/test/init
INIT_OUT=$(KERNELS)/kernel-init
INIT_IMAGE=$(INIT_OUT)/arch/alm/boot/Image

$(INIT)/init: test/init/init.s
	@$(MAKE) -s -C ../asc2-assembler all
	mkdir -p $(INIT)
	../asc2-assembler/asa test/init/init.s $(INIT)/init.fw
	tail -c +13 $(INIT)/init.fw > $@
	test "$$(wc -c < $@)" -eq 256

$(INIT)/initramfs.list: test/init/initramfs.list
	mkdir -p $(INIT)
	sed 's|@INIT@|$(INIT)/init|' test/init/initramfs.list > $@

$(INIT_OUT)/.config: $(SRC)/.copied $(INIT)/initramfs.list
	$(KMAKE) O=$(INIT_OUT) alm_nommu_defconfig
	$(SRC)/scripts/config --file $@ --set-str INITRAMFS_SOURCE $(INIT)/initramfs.list
	$(KMAKE) O=$(INIT_OUT) olddefconfig

.PHONY: init-image $(INIT_IMAGE)
init-image: $(INIT_IMAGE)
$(INIT_IMAGE): $(INIT_OUT)/.config $(INIT)/init
	$(KMAKE) O=$(INIT_OUT) Image

# The boot of that kernel on the machine with 8 MB of RAM: `boot/mkdisk.sh`
# puts it on a disk at the address that it is linked for, where its first
# word is its first instruction, and the loader of `boot/` starts it. The run
# ends with success at the line that `/init` prints in user mode, and prints
# the number of instructions up to there after the console's lines.
BOOT=$(BUILD)/test/boot
BOOT_KERNEL=$(INIT_IMAGE)
BOOT_ADDR=0x00030000
BOOT_UNTIL=init: hello from user mode
BOOT_MAX_RETIRED=4000000000
REFTRACE_8M=../asc2-tools/reftrace/asc_reftrace_8m

.PHONY: boot-check
boot-check: $(BOOT_KERNEL)
	@$(MAKE) -s -C boot all
	@$(MAKE) -s -C ../asc2-tools/reftrace asc_reftrace_8m
	@mkdir -p $(BOOT)
	@sh boot/mkdisk.sh $(BOOT_KERNEL) $(BOOT_ADDR) $(BOOT_ADDR) "" $(BOOT)/disk.img
	@$(REFTRACE_8M) -q -c -n $(BOOT_MAX_RETIRED) -u "$(BOOT_UNTIL)" -d $(BOOT)/disk.img -o $(BOOT)/console.txt boot/build/loader.bin > $(BOOT)/count.txt; \
	status=$$?; \
	cat $(BOOT)/console.txt; \
	echo; \
	if [ $$status -ne 0 ]; then \
		echo "FAILED: boot (status $$status, no '$(BOOT_UNTIL)' on the console)"; \
		exit 1; \
	fi; \
	echo "boot test: '$(BOOT_UNTIL)' after $$(sed -n 's/^retired //p' $(BOOT)/count.txt) instructions"

# The same boot, ended at the kernel's line before it starts `/init`. The
# early console of `linux/arch/alm/kernel/early_printk.c` prints the log from
# its first line on, until the driver of the console takes its place on the
# same data register. The kernel prints $(EARLY_FIRST) when it registers the
# early console and $(EARLY_HANDOVER) when it registers the driver. The first
# line must come before the second: a driver that starts with no early console
# prints the whole log again, and the line of `/init` alone cannot tell the
# two apart. The count is of the instructions from the loader's first one to
# the line of `/init`, and must be a number. The disk and the console are
# written in a scratch directory under `$(BUILD)/tmp`, removed on every exit.
EARLY_UNTIL=Run /init as init process
EARLY_FIRST=printk: legacy bootconsole [early0] enabled
EARLY_HANDOVER=printk: legacy console [ttyS0] enabled

.PHONY: early-check
early-check: $(BOOT_KERNEL)
	@$(MAKE) -s -C boot all
	@$(MAKE) -s -C ../asc2-tools/reftrace asc_reftrace_8m
	@mkdir -p $(BUILD)/tmp && tmp=$$(mktemp -d $(BUILD)/tmp/early.XXXXXX) || exit 1; \
	trap 'rm -rf "$$tmp"' EXIT; \
	trap 'exit 1' HUP INT TERM; \
	sh boot/mkdisk.sh $(BOOT_KERNEL) $(BOOT_ADDR) $(BOOT_ADDR) "" $$tmp/disk.img || exit 1; \
	$(REFTRACE_8M) -q -c -n $(BOOT_MAX_RETIRED) -u "$(EARLY_UNTIL)" -d $$tmp/disk.img -o $$tmp/console.txt boot/build/loader.bin > $$tmp/count.txt; \
	status=$$?; \
	cat $$tmp/console.txt; \
	echo; \
	if [ $$status -ne 0 ]; then \
		echo "FAILED: early console (status $$status, no '$(EARLY_UNTIL)' on the console)"; \
		exit 1; \
	fi; \
	awk -v end="$(EARLY_HANDOVER)" 'index($$0, end) { found = 1; exit } { print } END { exit !found }' $$tmp/console.txt > $$tmp/early.txt; \
	status=$$?; \
	if [ $$status -ne 0 ] || ! grep -q -F "$(EARLY_FIRST)" $$tmp/early.txt; then \
		echo "FAILED: early console (no '$(EARLY_FIRST)' before '$(EARLY_HANDOVER)')"; \
		exit 1; \
	fi; \
	retired=$$(sed -n 's/^retired //p' $$tmp/count.txt); \
	case $$retired in ''|*[!0-9]*) \
		echo "FAILED: early console (the count '$$retired' is no number)"; \
		exit 1 ;; \
	esac; \
	echo "early console test: $$(grep -c '' $$tmp/early.txt) lines before the driver of the console, '$(EARLY_UNTIL)' after $$retired instructions"

# The test of the drivers of `linux/drivers`: a third kernel, with the
# initramfs of `test/drivers`. Its `/init` is made as the one above and is
# 2048 bytes long. It reads the line that the runner types at its prompt,
# counts the ticks of a sleep of one second, writes the last sector of the
# disk and reads it back. The run ends with success at the last line of the
# program. The lines of the program and of the disk's driver on the console
# must then be those of `test/drivers/drivers.expect`, the last sector of the
# disk must hold what the program wrote, the words 0xa5c20000, 0xa5c20001 and
# so on, and the sectors before it must be as they were.
DRIVERS=$(BUILD)/test/drivers
DRIVERS_OUT=$(KERNELS)/kernel-drivers
DRIVERS_IMAGE=$(DRIVERS_OUT)/arch/alm/boot/Image
DRIVERS_DISK_KB=8192
DRIVERS_PROMPT=drivers>
DRIVERS_UNTIL=drivers: done
DRIVERS_MAX_RETIRED=4000000000

$(DRIVERS)/init: test/drivers/init.s
	@$(MAKE) -s -C ../asc2-assembler all
	mkdir -p $(DRIVERS)
	../asc2-assembler/asa test/drivers/init.s $(DRIVERS)/init.fw
	tail -c +13 $(DRIVERS)/init.fw > $@.part
	test "$$(wc -c < $@.part)" -eq 2048
	mv $@.part $@

$(DRIVERS)/initramfs.list: test/drivers/initramfs.list
	mkdir -p $(DRIVERS)
	sed 's|@INIT@|$(DRIVERS)/init|' test/drivers/initramfs.list > $@

$(DRIVERS_OUT)/.config: $(SRC)/.copied $(DRIVERS)/initramfs.list
	$(KMAKE) O=$(DRIVERS_OUT) alm_nommu_defconfig
	$(SRC)/scripts/config --file $@ --set-str INITRAMFS_SOURCE $(DRIVERS)/initramfs.list
	$(KMAKE) O=$(DRIVERS_OUT) olddefconfig

.PHONY: drivers-image $(DRIVERS_IMAGE)
drivers-image: $(DRIVERS_IMAGE)
$(DRIVERS_IMAGE): $(DRIVERS_OUT)/.config $(DRIVERS)/init
	$(KMAKE) O=$(DRIVERS_OUT) Image

.PHONY: drivers-check
drivers-check: $(DRIVERS_IMAGE)
	@$(MAKE) -s -C boot all
	@$(MAKE) -s -C ../asc2-tools/reftrace asc_reftrace_8m
	@sh boot/mkdisk.sh $(DRIVERS_IMAGE) $(BOOT_ADDR) $(BOOT_ADDR) "" $(DRIVERS)/disk.img $(DRIVERS_DISK_KB)
	@$(REFTRACE_8M) -q -c -n $(DRIVERS_MAX_RETIRED) -u "$(DRIVERS_UNTIL)" -i test/drivers/session.in -p "$(DRIVERS_PROMPT)" -d $(DRIVERS)/disk.img -s $(DRIVERS)/disk.out -o $(DRIVERS)/console.txt boot/build/loader.bin > $(DRIVERS)/count.txt; \
	status=$$?; \
	if [ $$status -ne 0 ]; then \
		cat $(DRIVERS)/console.txt; \
		echo; \
		echo "FAILED: drivers (status $$status, no '$(DRIVERS_UNTIL)' on the console)"; \
		exit 1; \
	fi
	@$(MAKE) -s drivers-compare
	@echo "drivers test: $$(grep -c '' test/drivers/drivers.expect) lines and the sector as expected, after $$(sed -n 's/^retired //p' $(DRIVERS)/count.txt) instructions"

# What the run of `drivers-check` has left is compared here: the console in
# `console.txt`, without the carriage returns of a terminal, and the disk
# before and after the run in `disk.img` and `disk.out`.
.PHONY: drivers-compare
drivers-compare:
	@tr -d '\r' < $(DRIVERS)/console.txt | grep -e '^drivers' -e '^almda: ' > $(DRIVERS)/lines.txt; \
	if ! cmp -s test/drivers/drivers.expect $(DRIVERS)/lines.txt; then \
		cat $(DRIVERS)/console.txt; \
		echo; \
		echo "FAILED: drivers (the console's lines differ from test/drivers/drivers.expect)"; \
		exit 1; \
	fi
	@python3 -I -c 'import struct, sys; sys.stdout.buffer.write(b"".join(struct.pack("<I", 0xa5c20000 + n) for n in range(1024)))' > $(DRIVERS)/sector.bin
	@if ! tail -c 4096 $(DRIVERS)/disk.out | cmp -s - $(DRIVERS)/sector.bin; then \
		echo "FAILED: drivers (the last sector of the disk is not the one that the program wrote)"; \
		exit 1; \
	fi
	@if ! cmp -s -n $$((($(DRIVERS_DISK_KB) - 4) * 1024)) $(DRIVERS)/disk.img $(DRIVERS)/disk.out; then \
		echo "FAILED: drivers (a sector before the last one has changed)"; \
		exit 1; \
	fi

# The test of head.S and entry.S that needs no compiler for the kernel. The
# two files are assembled with `asa` and linked with `test/entry/harness.c`,
# built by TinyCC, in place of the kernel's C; the image runs on the emulator
# and prints a line for each thing that the assembly must do.
ASA=../asc2-assembler/asa
TCC=../asc2-tcc/build/tcc
LIBTCC1=../asc2-tcc/build/libtcc1.a
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace

ENTRY=$(BUILD)/test/entry
ENTRY_INC=-I test/entry/include -I linux/arch/alm/include -DCONFIG_PAGE_OFFSET=0x80000000
ENTRY_CPP=gcc -E -P -x assembler-with-cpp -nostdinc -undef -D__ASSEMBLER__ -D__ASSEMBLY__ -D_start=kernel_start $(ENTRY_INC)
ENTRY_OBJS=$(ENTRY)/boot.o $(ENTRY)/head.o $(ENTRY)/entry.o $(ENTRY)/user.o $(ENTRY)/harness.o $(ENTRY)/console.o
ENTRY_MAX_RETIRED=1000000

# The tools of the two tests that need no compiler for the kernel.
.PHONY: check-tools
check-tools:
	@$(MAKE) -s -C ../asc2-assembler all
	@$(MAKE) -s -C ../asc2-tcc all
	@$(MAKE) -s -C ../asc2-tools/elf2fw all
	@$(MAKE) -s -C ../asc2-tests $(REFTRACE)

.PHONY: check
check: check-tools
	@mkdir -p $(ENTRY)
	@for file in head entry; do \
		$(ENTRY_CPP) linux/arch/alm/kernel/$$file.S | python3 -I test/entry/kasm2asa.py > $(ENTRY)/$$file.s || exit 1; \
		$(ASA) -c $(ENTRY)/$$file.s $(ENTRY)/$$file.o || exit 1; \
	done
	@$(ASA) -c test/entry/boot.s $(ENTRY)/boot.o
	@$(ASA) -c test/entry/user.s $(ENTRY)/user.o
	@$(ASA) -c ../asc2-tests/c/console.s $(ENTRY)/console.o
	@$(TCC) -c $(ENTRY_INC) -o $(ENTRY)/harness.o test/entry/harness.c
	@$(TCC) -nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000 -o $(ENTRY)/entry.elf $(ENTRY_OBJS) $(LIBTCC1)
	@$(ELF2FW) $(ENTRY)/entry.elf $(ENTRY)/entry.bin
	@$(REFTRACE) -q -r -n $(ENTRY_MAX_RETIRED) -o $(ENTRY)/entry.out $(ENTRY)/entry.bin 2> $(ENTRY)/entry.log; \
	status=$$?; \
	if [ $$status -ne 0 ]; then \
		cat $(ENTRY)/entry.log; \
		grep -v '^ok ' $(ENTRY)/entry.out; \
		echo "FAILED: entry (status $$status)"; \
		exit 1; \
	fi
	@if ! cmp -s test/entry/entry.expect $(ENTRY)/entry.out; then \
		echo "FAILED: entry (the console output differs from test/entry/entry.expect)"; \
		exit 1; \
	fi
	@echo "entry test: $$(grep -c '^ok ' $(ENTRY)/entry.out) checks passed, 0 FAILED"
	@$(MAKE) -s standin-check

# The test of the drivers of `linux/drivers` that needs no compiler for the
# kernel. TinyCC builds the four drivers as they are: every header that a
# driver names becomes a line that includes `test/drivers/standin/kernel.h`,
# all but the port's `asm/machine.h`. They are linked with kernel.c there,
# which stands in for the kernel's side of their interfaces, and with
# checks.c, which calls them as the kernel does. The image runs on the
# emulator of the Tang Nano 20K, whose disk reaches only the RAM below
# RP_DMA_SIZE, with a typed line and a disk of 13 sectors. Its console, with each
# carriage return shown as `^M`, must be `test/drivers/standin/checks.expect`.
# The run takes about 1.1 million instructions, many of them in the loop,
# as TinyCC compiles it, that sums each sector that the driver of the disk
# moves.
STANDIN=$(BUILD)/test/standin
STANDIN_DRIVERS=linux/drivers/irqchip/irq-alm-pic.c linux/drivers/clocksource/timer-alm-pit.c linux/drivers/tty/alm_console.c linux/drivers/block/alm_disk.c
STANDIN_INC=-I $(STANDIN)/include -I test/drivers/standin -I linux/arch/alm/include
STANDIN_OBJS=$(STANDIN)/boot.o $(STANDIN)/checks.o $(STANDIN)/kernel.o $(patsubst %.c,$(STANDIN)/%.o,$(notdir $(STANDIN_DRIVERS))) $(STANDIN)/console.o
STANDIN_DISK_BYTES=53248
STANDIN_MAX_RETIRED=2000000
STANDIN_REFTRACE=../asc2-tools/reftrace/asc_reftrace_tang

.PHONY: standin-check
standin-check: check-tools
	@$(MAKE) -s -C ../asc2-tools/reftrace asc_reftrace_tang
	@mkdir -p $(STANDIN)
	@for name in $$(sed -n 's/^#include <\(.*\)>$$/\1/p' $(STANDIN_DRIVERS) | sort -u); do \
		if [ "$$name" != asm/machine.h ]; then \
			mkdir -p $(STANDIN)/include/$$(dirname $$name) || exit 1; \
			echo '#include <kernel.h>' > $(STANDIN)/include/$$name || exit 1; \
		fi; \
	done
	@$(ASA) -c test/drivers/standin/boot.s $(STANDIN)/boot.o
	@$(ASA) -c ../asc2-tests/c/console.s $(STANDIN)/console.o
	@for file in test/drivers/standin/checks.c test/drivers/standin/kernel.c $(STANDIN_DRIVERS); do \
		$(TCC) -c $(STANDIN_INC) -o $(STANDIN)/$$(basename $$file .c).o $$file || exit 1; \
	done
	@$(TCC) -nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000 -o $(STANDIN)/standin.elf $(STANDIN_OBJS) $(LIBTCC1)
	@$(ELF2FW) $(STANDIN)/standin.elf $(STANDIN)/standin.bin
	@head -c $(STANDIN_DISK_BYTES) /dev/zero > $(STANDIN)/disk.img
	@$(STANDIN_REFTRACE) -q -r -n $(STANDIN_MAX_RETIRED) -i test/drivers/session.in -d $(STANDIN)/disk.img -o $(STANDIN)/console.txt $(STANDIN)/standin.bin 2> $(STANDIN)/standin.log; \
	status=$$?; \
	cat -v $(STANDIN)/console.txt > $(STANDIN)/standin.out; \
	if [ $$status -ne 0 ]; then \
		cat $(STANDIN)/standin.log; \
		grep -v '^ok ' $(STANDIN)/standin.out; \
		echo "FAILED: drivers stand-in (status $$status)"; \
		exit 1; \
	fi
	@if ! cmp -s test/drivers/standin/checks.expect $(STANDIN)/standin.out; then \
		echo "FAILED: drivers stand-in (the console output differs from test/drivers/standin/checks.expect)"; \
		exit 1; \
	fi
	@echo "drivers stand-in test: $$(grep -c '^ok ' $(STANDIN)/standin.out) checks passed, 0 FAILED"

# The test of the memory code of `linux/arch/alm/mm` that needs no compiler
# for the kernel. The port's files are copied and patched as the kernel's
# build has them, without the kernel. TinyCC builds the four C files of the
# memory code as they are: every header that they and the port's own headers
# name becomes a line that includes `test/mmu/kernel.h`, all but the headers
# of the port that TinyCC can read. `asa` assembles head.S and entry.S, as
# the kernel with the MMU has them, and mm/uaccess.S, whose entries of the
# exception table go into its data between two labels. They are linked with
# kernel.c, which stands in for the rest of the kernel, and with checks.c,
# and the image runs on the machine with 8 MB of RAM, with paging on. Its
# console must be `test/mmu/checks.expect`.
MMU=$(BUILD)/test/mmu
# mmu-check removes $(MMU)/src and $(MMU)/include: an empty MMU would make them /src and /include
ifneq ($(words $(MMU)),1)
$(error MMU is empty or has a space, which would make the folders that mmu-check removes /src and /include, or split them: nothing was done)
endif
ifneq "$(MMU)" "$(strip $(MMU))"
$(error MMU has a space around it, which would split the paths of mmu-check: nothing was done)
endif
MMU_PORT=$(MMU)/src/arch/alm
MMU_C=$(MMU_PORT)/mm/fault.c $(MMU_PORT)/mm/extable.c $(MMU_PORT)/mm/pgtable.c $(MMU_PORT)/mm/init.c
MMU_REAL=asm/machine.h asm/page.h asm/pgtable.h asm/pgalloc.h asm/processor.h asm/ptrace.h asm/traps.h asm/mmu_context.h uapi/asm/ptrace.h
MMU_DEFS=-DCONFIG_MMU -DCONFIG_PAGE_OFFSET=0x80000000
MMU_INC=-I $(MMU)/include -I test/mmu -I test/entry/include -I $(MMU_PORT)/include $(MMU_DEFS)
MMU_CPP=gcc -E -P -x assembler-with-cpp -nostdinc -undef -D__ASSEMBLER__ -D__ASSEMBLY__ -D_start=kernel_start -I test/mmu/include -I test/entry/include -I $(MMU_PORT)/include $(MMU_DEFS)
MMU_OBJS=$(MMU)/boot.o $(MMU)/head.o $(MMU)/entry.o $(MMU)/uaccess.o $(MMU)/checks.o $(MMU)/kernel.o $(patsubst %.c,$(MMU)/%.o,$(notdir $(MMU_C))) $(MMU)/console.o
MMU_MAX_RETIRED=10000000
ELF2FW_8M=../asc2-tools/elf2fw/asc_elf2fw_8m

.PHONY: mmu-check
mmu-check:
	@$(MAKE) -s -C ../asc2-assembler all
	@$(MAKE) -s -C ../asc2-tcc all
	@$(MAKE) -s -C ../asc2-tools/elf2fw all
	@$(MAKE) -s -C ../asc2-tools/reftrace asc_reftrace_8m
	@rm -rf "$(MMU)/src" "$(MMU)/include"
	@mkdir -p $(MMU)/src $(MMU)/include
	@cp -R linux/arch $(MMU)/src/
	@for patch in $(PORT_PATCHES); do patch -s -d $(MMU)/src -p1 < $$patch || exit 1; done
	@for name in $$(sed -n 's/^#include <\(.*\)>$$/\1/p' $(MMU_C) $(addprefix $(MMU_PORT)/include/,$(MMU_REAL)) | sort -u); do \
		case " $(MMU_REAL) " in *" $$name "*) continue ;; esac; \
		mkdir -p $(MMU)/include/$$(dirname $$name) || exit 1; \
		echo '#include <kernel.h>' > $(MMU)/include/$$name || exit 1; \
	done
	@for file in kernel/head kernel/entry mm/uaccess; do \
		$(MMU_CPP) $(MMU_PORT)/$$file.S | python3 -I test/entry/kasm2asa.py > $(MMU)/$$(basename $$file).s || exit 1; \
	done
	@{ printf '.global __start___ex_table\n.global __stop___ex_table\n.section .data\n__start___ex_table:\n.section .text\n'; \
		cat $(MMU)/uaccess.s; \
		printf '.section .data\n__stop___ex_table:\n'; } > $(MMU)/uaccess.tmp
	@mv $(MMU)/uaccess.tmp $(MMU)/uaccess.s
	@for file in head entry uaccess; do \
		$(ASA) -c $(MMU)/$$file.s $(MMU)/$$file.o || exit 1; \
	done
	@$(ASA) -c test/mmu/boot.s $(MMU)/boot.o
	@$(ASA) -c ../asc2-tests/c/console.s $(MMU)/console.o
	@for file in test/mmu/checks.c test/mmu/kernel.c $(MMU_C); do \
		$(TCC) -c $(MMU_INC) -o $(MMU)/$$(basename $$file .c).o $$file || exit 1; \
	done
	@$(TCC) -nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000 -o $(MMU)/mmu.elf $(MMU_OBJS) $(LIBTCC1)
	@$(ELF2FW_8M) $(MMU)/mmu.elf $(MMU)/mmu.bin
	@$(REFTRACE_8M) -q -r -n $(MMU_MAX_RETIRED) -o $(MMU)/mmu.out $(MMU)/mmu.bin 2> $(MMU)/mmu.log; \
	status=$$?; \
	if [ $$status -ne 0 ]; then \
		cat $(MMU)/mmu.log; \
		grep -v '^ok ' $(MMU)/mmu.out; \
		echo "FAILED: mmu (status $$status)"; \
		exit 1; \
	fi
	@if ! cmp -s test/mmu/checks.expect $(MMU)/mmu.out; then \
		echo "FAILED: mmu (the console output differs from test/mmu/checks.expect)"; \
		exit 1; \
	fi
	@echo "mmu test: $$(grep -c '^ok ' $(MMU)/mmu.out) checks passed, 0 FAILED"

# The kernel with the MMU, `alm_defconfig`, and the test of its boot. Its
# initramfs is that of `test/mmu/init`, whose one program is `/init`, a
# static ELF file linked for 0x00400000 that TinyCC builds from init.c and
# `asa` from start.s. The program prints a line through `/dev/kmsg` for each
# thing that needs page tables and halts the machine.
MMU_INIT=$(BUILD)/test/mmu-init
MMU_OUT=$(KERNELS)/kernel-mmu
MMU_IMAGE=$(MMU_OUT)/arch/alm/boot/Image

.PHONY: mmu-init
mmu-init: $(MMU_INIT)/init
$(MMU_INIT)/init: test/mmu/init/init.c test/mmu/init/start.s
	@$(MAKE) -s -C ../asc2-assembler all
	@$(MAKE) -s -C ../asc2-tcc all
	mkdir -p $(MMU_INIT)
	$(ASA) -c test/mmu/init/start.s $(MMU_INIT)/start.o
	$(TCC) -c -o $(MMU_INIT)/init.o test/mmu/init/init.c
	$(TCC) -nostdlib -static -Wl,-Ttext=0x00400000 -o $@ $(MMU_INIT)/start.o $(MMU_INIT)/init.o $(LIBTCC1)

$(MMU_INIT)/initramfs.list: test/mmu/init/initramfs.list
	mkdir -p $(MMU_INIT)
	sed 's|@INIT@|$(MMU_INIT)/init|' test/mmu/init/initramfs.list > $@

$(MMU_OUT)/.config: $(SRC)/.copied $(MMU_INIT)/initramfs.list
	$(KMAKE) O=$(MMU_OUT) alm_defconfig
	$(SRC)/scripts/config --file $@ --set-str INITRAMFS_SOURCE $(MMU_INIT)/initramfs.list
	$(KMAKE) O=$(MMU_OUT) olddefconfig

.PHONY: mmu-image $(MMU_IMAGE)
mmu-image: $(MMU_IMAGE)
$(MMU_IMAGE): $(MMU_OUT)/.config $(MMU_INIT)/init
	$(KMAKE) O=$(MMU_OUT) Image

# The boot of that kernel on the machine with 8 MB of RAM, from the disk and
# the loader as in `boot-check`. The run ends with success when the kernel
# says that it has halted. The lines of `/init` on the console must be
# `test/mmu/init/init.expect`, and the kernel must not have reported a page
# in a state that it may not be in, or a fault of its own.
MMU_BOOT=$(BUILD)/test/mmu-boot
MMU_BOOT_UNTIL=reboot: System halted
MMU_BOOT_BAD=Bad page|BUG|Oops|Unable to handle|Kernel panic
# /dev/kmsg takes ten lines in five seconds from one opener unless told not to,
# and /init writes more.
MMU_BOOT_CMDLINE=printk.devkmsg=on

.PHONY: mmu-boot-check
mmu-boot-check: $(MMU_IMAGE)
	@$(MAKE) -s -C boot all
	@$(MAKE) -s -C ../asc2-tools/reftrace asc_reftrace_8m
	@mkdir -p $(MMU_BOOT)
	@sh boot/mkdisk.sh $(MMU_IMAGE) $(BOOT_ADDR) $(BOOT_ADDR) "$(MMU_BOOT_CMDLINE)" $(MMU_BOOT)/disk.img
	@$(REFTRACE_8M) -q -c -n $(BOOT_MAX_RETIRED) -u "$(MMU_BOOT_UNTIL)" -d $(MMU_BOOT)/disk.img -o $(MMU_BOOT)/console.txt boot/build/loader.bin > $(MMU_BOOT)/count.txt; \
	status=$$?; \
	cat $(MMU_BOOT)/console.txt; \
	echo; \
	if [ $$status -ne 0 ]; then \
		echo "FAILED: mmu boot (status $$status, no '$(MMU_BOOT_UNTIL)' on the console)"; \
		exit 1; \
	fi
	@if grep -E -q '$(MMU_BOOT_BAD)' $(MMU_BOOT)/console.txt; then \
		echo "FAILED: mmu boot (the kernel has reported a fault of its own)"; \
		exit 1; \
	fi
	@tr -d '\r' < $(MMU_BOOT)/console.txt | grep '^mmu: ' > $(MMU_BOOT)/init.out; \
	if ! cmp -s test/mmu/init/init.expect $(MMU_BOOT)/init.out; then \
		echo "FAILED: mmu boot (the lines of /init differ from test/mmu/init/init.expect)"; \
		exit 1; \
	fi
	@echo "mmu boot test: $$(grep -c '^mmu: ok ' $(MMU_BOOT)/init.out) checks passed, 0 FAILED, after $$(sed -n 's/^retired //p' $(MMU_BOOT)/count.txt) instructions"

# The system that boots to the shell of BusyBox on the machine with 8 MB of
# RAM. `rootfs/` builds the root: the list that puts it into the kernel as
# its initramfs, and the ext2 image that is the partition of the disk. The
# kernel is the one with the MMU, `alm_defconfig`, with ext2 for that
# partition, and it boots quietly, so that its messages do not mix with the
# lines of the shell. `make busybox-disk` writes `build/busybox.img`, the
# disk that the loader of `boot/` starts. The suite of
# `../asc2-tests/linux-mmu/` configures its kernel the same way and adds
# its programs to the partition.
BUSYBOX_OUT=$(KERNELS)/kernel-busybox
BUSYBOX_IMAGE=$(BUSYBOX_OUT)/arch/alm/boot/Image
BUSYBOX_DISK=$(KERNELS)/busybox.img
ROOTFS=$(abspath rootfs/build)

.PHONY: rootfs
rootfs: $(SRC)/.copied
	$(MAKE) -C rootfs BUILD=$(ROOTFS) all

$(BUSYBOX_OUT)/.config: $(SRC)/.copied $(ROOTFS)/initramfs.list
	$(KMAKE) O=$(BUSYBOX_OUT) alm_defconfig
	$(SRC)/scripts/config --file $@ --set-str INITRAMFS_SOURCE $(ROOTFS)/initramfs.list --enable EXT2_FS
	$(KMAKE) O=$(BUSYBOX_OUT) olddefconfig

.PHONY: busybox-image
busybox-image: rootfs
	$(MAKE) $(BUSYBOX_OUT)/.config
	$(KMAKE) O=$(BUSYBOX_OUT) Image

.PHONY: busybox-disk
busybox-disk: busybox-image
	$(MAKE) -C boot all
	@set -e; tmp=$$(mktemp -d "$(dir $(BUSYBOX_DISK)).disk.XXXXXX"); \
	trap 'rm -rf "$$tmp"' EXIT; trap 'exit 1' HUP INT TERM; \
	sh boot/mkdisk.sh $(BUSYBOX_IMAGE) $(BOOT_ADDR) $(BOOT_ADDR) quiet "$$tmp/disk"; \
	sh rootfs/mkpart.sh "$$tmp/disk" $(ROOTFS)/rootfs.ext2; \
	perl -e 'rename($$ARGV[0], $$ARGV[1]) or die "$$!\n"' -- "$$tmp/disk" "$(BUSYBOX_DISK)"

.PHONY: clean
clean:
	rm -rf "$(BUILD)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
