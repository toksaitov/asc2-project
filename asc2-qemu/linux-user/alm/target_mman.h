/*
 * Where mmap places the areas of an Alm process, from TASK_UNMAPPED_BASE,
 * and a position-independent program, at ELF_ET_DYN_BASE, as the kernel
 * with the MMU places them: `asm/processor.h` and `asm/elf.h` of
 * `arch/alm`.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef ALM_TARGET_MMAN_H
#define ALM_TARGET_MMAN_H

#define TASK_UNMAPPED_BASE 0x30000000

// TASK_SIZE / 3 * 2, at the start of its page, as the kernel's loader takes it
#define ELF_ET_DYN_BASE    0x4aaaa000

#include "../generic/target_mman.h"

#endif /* ALM_TARGET_MMAN_H */
