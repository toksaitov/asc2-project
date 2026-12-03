# The suite of Linux without the MMU: the kernel of `../../asc2-linux` with
# the programs of its `user/` in its initramfs, booted from a disk by the
# loader of `boot/` on the machine with 8 MB of RAM.
#
# * `boot`: the run ends with success at the shell's first prompt and prints
#   the number of instructions up to there.
# * `session`: the lines of `session.in` are typed at the prompts of the
#   shell. The shell prints a line, lists the root, reads a file of /proc,
#   and starts a second shell, which starts `hello`. The run ends when the
#   last `exit` has ended the first shell, `/init` has asked the kernel to
#   halt, and the CPU is parked: halted with interrupts off. The CPU parks
#   with whatever `r0` holds, so the run ends with the status of a pass or
#   of a failure code, and any other status fails. The console from the
#   first prompt on, with the numbers of `/proc/meminfo` taken out, must be
#   the lines of `session.expect`, which end with the kernel's line of the
#   halt.
#
# The kernel takes its configuration from `alm_nommu_defconfig` with the
# list of `user/` for its initramfs, and is built in `build/kernel`.

FOLDER_VARIABLES=BUILD_DIR LINUX_DIR OUT REFTRACE_DIR SRC
include ../../folders.mk

LINUX_DIR=$(abspath ../../asc2-linux)
# The release of `../../asc2-linux/Makefile`
VERSION=6.18.65
SRC=$(LINUX_DIR)/build/linux-$(VERSION)
LLVM=$(abspath ../../asc2-llvm/build/bin)/
HOSTTOOLS=HOSTCC=gcc HOSTCXX=g++ HOSTLD=ld HOSTAR=ar
KMAKE=$(MAKE) -C $(SRC) ARCH=alm LLVM=$(LLVM) $(HOSTTOOLS)

BUILD_DIR=$(abspath build)
OUT=$(BUILD_DIR)/kernel
IMAGE=$(OUT)/arch/alm/boot/Image
LIST=$(LINUX_DIR)/user/build/initramfs.list
LOADER=$(LINUX_DIR)/boot/build/loader.bin
REFTRACE_DIR=../../asc2-tools/reftrace
REFTRACE_8M=$(REFTRACE_DIR)/asc_reftrace_8m

# The kernel is linked to run at this address, and its first word is its
# first instruction.
KERNEL_ADDR=0x00030000
# The shell's prompt, "# ": the space keeps it from matching the "#1" of
# the kernel's version line.
EMPTY=
PROMPT=\# $(EMPTY)
# The most instructions of a run, some times what a boot or a session takes,
# so that a kernel that never halts fails in seconds
MAX_RETIRED=200000000

.PHONY: all
all: boot session

# The tree, the programs and their list. Each make knows what it has built.
.PHONY: user
user:
	$(MAKE) -C $(LINUX_DIR) tree
	$(MAKE) -C $(LINUX_DIR)/user all

$(OUT)/.config: $(SRC)/.copied $(LIST)
	$(KMAKE) O=$(OUT) alm_nommu_defconfig
	$(SRC)/scripts/config --file $@ --set-str INITRAMFS_SOURCE $(LIST)
	$(KMAKE) O=$(OUT) olddefconfig

# The kernel's own Makefile knows what is out of date, the initramfs too.
.PHONY: kernel
kernel: user
	$(MAKE) $(OUT)/.config
	$(KMAKE) O=$(OUT) Image

$(BUILD_DIR)/disk.img: kernel
	$(MAKE) -C $(LINUX_DIR)/boot all
	$(MAKE) -C $(REFTRACE_DIR) asc_reftrace_8m
	sh $(LINUX_DIR)/boot/mkdisk.sh $(IMAGE) $(KERNEL_ADDR) $(KERNEL_ADDR) "" $@

.PHONY: boot
boot: $(BUILD_DIR)/disk.img
	@$(REFTRACE_8M) -q -c -n $(MAX_RETIRED) -u "$(PROMPT)" -d $(BUILD_DIR)/disk.img \
	  -o $(BUILD_DIR)/boot.out $(LOADER) > $(BUILD_DIR)/boot.count; \
	status=$$?; \
	if [ $$status -ne 0 ]; then \
		tail -n 20 $(BUILD_DIR)/boot.out; echo; \
		echo "FAILED: linux/boot (status $$status, no prompt on the console)"; \
		exit 1; \
	fi; \
	echo "passed: linux/boot (the shell's prompt after $$(sed -n 's/^retired //p' $(BUILD_DIR)/boot.count) instructions)"

.PHONY: session
session: $(BUILD_DIR)/disk.img
	@$(REFTRACE_8M) -q -c -n $(MAX_RETIRED) -i session.in -p "$(PROMPT)" \
	  -d $(BUILD_DIR)/disk.img -o $(BUILD_DIR)/session.out $(LOADER) > $(BUILD_DIR)/session.count 2> $(BUILD_DIR)/session.log; \
	status=$$?; \
	if [ $$status -ne 0 ] && [ $$status -ne 1 ]; then \
		tail -n 20 $(BUILD_DIR)/session.out; echo; cat $(BUILD_DIR)/session.log; \
		echo "FAILED: linux/session (status $$status, the CPU is not parked)"; \
		exit 1; \
	fi; \
	tr -d '\r' < $(BUILD_DIR)/session.out | sed -n '/^# /,$$p' | \
	  sed 's/^\([A-Za-z_()]*: *\)[0-9][0-9]*\( kB\)*$$/\1N\2/' > $(BUILD_DIR)/session.lines; \
	if ! diff -u session.expect $(BUILD_DIR)/session.lines; then \
		echo "FAILED: linux/session (the console output differs)"; \
		exit 1; \
	fi; \
	echo "passed: linux/session (the machine halts after $$(sed -n 's/^retired //p' $(BUILD_DIR)/session.count) instructions)"

.PHONY: clean
clean:
	rm -rf build

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
