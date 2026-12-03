/*
 * The ELF files that qemu-alm loads: 32-bit, little-endian, machine EM_ALM,
 * as `elf_check_arch` of the kernel's `asm/elf.h` takes them. The kernel
 * gives no hardware capabilities and no platform, and neither does
 * qemu-alm.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef ALM_TARGET_ELF_H
#define ALM_TARGET_ELF_H

#include "target_ptrace.h"

#ifndef EM_ALM
#define EM_ALM 0xA5C2
#endif

#define ELF_MACHINE EM_ALM
#define ELF_CLASS   ELFCLASS32

/* The stack ends at STACK_TOP of the kernel, which is its TASK_SIZE. */
#define TARGET_STACK_TOP 0x70000000

#endif /* ALM_TARGET_ELF_H */
