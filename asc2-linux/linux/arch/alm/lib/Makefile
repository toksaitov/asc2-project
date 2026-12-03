# SPDX-License-Identifier: GPL-2.0

# The machine has no instruction that divides. The compiler calls the
# functions of division.c, which asc2-linux/tools/copy-lib.sh copies from the
# runtime library of clang, asc2-llvm/lib.
lib-y := division.o

# The copies of a program's memory are those of uaccess.S without the MMU and
# those of mm/uaccess.S with it.
ifndef CONFIG_MMU
lib-y += uaccess.o
endif

# The file names no header, since it is the same file in every program. GCC
# names the same check -Wmissing-declarations.
CFLAGS_division.o += -Wno-missing-prototypes
ifdef CONFIG_CC_IS_GCC
CFLAGS_division.o += -Wno-missing-declarations
endif
