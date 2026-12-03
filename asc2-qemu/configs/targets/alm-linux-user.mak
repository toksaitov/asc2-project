# Alm programs of Linux with the MMU, in the user mode: qemu-alm. The calls
# are those of the kernel's `arch/alm/kernel/Makefile.syscalls`.
#
# SPDX-License-Identifier: GPL-2.0-or-later
TARGET_ARCH=alm
TARGET_SYSTBL_ABI=common,32,alm
TARGET_SYSTBL=syscall.tbl
TARGET_XML_FILES= alm-core.xml alm-sys.xml alm-dot.xml
TARGET_LONG_BITS=32
TARGET_NOT_USING_LEGACY_NATIVE_ENDIAN_API=y
