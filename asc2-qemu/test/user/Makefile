# The checks of the user mode, qemu-alm, one target each; user.sh says what
# each proves. `make` here runs all but `kernel`, which runs the same
# programs in the kernel with the MMU on asc_reftrace_8m and takes some
# minutes. QEMU must be built first, by `make` in asc2-qemu.
#
# SPDX-License-Identifier: GPL-2.0-or-later

FOLDER_VARIABLES=BUILD MMU_TESTS PROJECT SYSROOT UAPI
include ../../../folders.mk

PROJECT=$(abspath ../../..)
LLVM=$(PROJECT)/asc2-llvm/build/bin/
SYSROOT=$(PROJECT)/asc2-musl/build/sysroot
UAPI=$(PROJECT)/asc2-linux/rootfs/build/uapi
RTLIB=$(LLVM)../lib/clang/23/lib/alm/libclang_rt.builtins.a
BUILD=$(abspath ../../build/user)
MMU_TESTS=$(PROJECT)/asc2-tests/linux-mmu

CHECKS=syscall-tbl examples musl busybox array signals tls mmap binfmt
PROGRAMS=$(BUILD)/signals $(BUILD)/tls $(BUILD)/mmap $(BUILD)/array

.PHONY: all $(CHECKS) kernel root programs
all: $(CHECKS)

# Programs of musl, built as the session of the MMU suite builds its own,
# after the root of BusyBox, which builds musl and the kernel's headers.
MUSL_CC=$(LLVM)clang --target=alm -fhosted -nostdinc -isystem $(SYSROOT)/include \
	-isystem $(UAPI)/include -isystem $(LLVM)../lib/clang/23/include \
	-D__linux__ -D__unix__ -O2 -Wl,--image-base=0x00400000 \
	$(SYSROOT)/lib/crt1.o $(SYSROOT)/lib/crti.o -L$(SYSROOT)/lib
MUSL_LIBS=-lc $(SYSROOT)/lib/crtn.o

root:
	$(MAKE) -C $(PROJECT)/asc2-linux tree
	$(MAKE) -C $(PROJECT)/asc2-linux/rootfs all

$(BUILD)/signals: signals.c root
	mkdir -p $(BUILD)
	$(MUSL_CC) -o $@ signals.c $(MUSL_LIBS)
	chmod 755 $@

$(BUILD)/tls: tls.c root
	mkdir -p $(BUILD)
	$(MUSL_CC) -o $@ tls.c $(MUSL_LIBS)
	chmod 755 $@

$(BUILD)/mmap: mmap.c root
	mkdir -p $(BUILD)
	$(MUSL_CC) -o $@ mmap.c $(MUSL_LIBS)
	chmod 755 $@

$(BUILD)/array: $(MMU_TESTS)/array.c root
	mkdir -p $(BUILD)
	$(MUSL_CC) -o $@ $(MMU_TESTS)/array.c $(MUSL_LIBS)
	chmod 755 $@

programs: $(PROGRAMS)

syscall-tbl: root
	sh user.sh $@

examples:
	$(MAKE) -C ../../examples
	sh user.sh $@

musl: root
	$(MAKE) -C $(PROJECT)/asc2-musl test-build RTLIB=$(RTLIB)
	sh user.sh $@

busybox: root
	sh user.sh $@

array signals tls mmap: programs
	sh user.sh $@

binfmt: programs
	$(MAKE) -C ../../examples
	$(MAKE) -C $(PROJECT)/asc2-musl test-build RTLIB=$(RTLIB)
	sh user.sh $@

# The kernel of the MMU suite, its loader and the machine with 8 MB of RAM.
kernel: programs
	$(MAKE) -C $(MMU_TESTS) kernel
	$(MAKE) -C $(PROJECT)/asc2-linux/boot all
	$(MAKE) -C $(PROJECT)/asc2-tools/reftrace asc_reftrace_8m
	sh user.sh $@

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
