# SPDX-License-Identifier: GPL-2.0
#
# The flags and the targets of Linux for Alm. The top Makefile includes this
# file.
#

KBUILD_DEFCONFIG := alm_nommu_defconfig

# A `call` reaches 128 KB either way and the kernel is larger. The calls stay
# short; `ld.lld` sends one that cannot reach its function through a thunk
# that loads the address into a register and jumps through it.
#
# clang and GCC put each function in a section of its own, but the
# kernel's linker script takes `.text.NAME` only when it collects garbage, which
# this port does not. The functions stay in the `.text` of their object; the
# objects are short, and the thunks go between them.
KBUILD_CFLAGS += -fno-function-sections

OBJCOPYFLAGS := -O binary -R .note -R .comment -S

libs-y += arch/alm/lib/

boot := arch/alm/boot

# `Image` is the kernel as the loader reads it from the disk: the bytes of
# `vmlinux` from its first address on.
all: Image

PHONY += Image
Image: vmlinux
	$(Q)$(MAKE) $(build)=$(boot) $(boot)/$@

define archhelp
  echo  '* Image           - The kernel as raw bytes (arch/alm/boot/Image)'
endef
