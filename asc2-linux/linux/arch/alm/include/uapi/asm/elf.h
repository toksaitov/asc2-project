/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
/*
 * The relocations of an Alm ELF file, as asc.h of the emulator numbers them,
 * and the registers of a core file.
 */
#ifndef _UAPI_ASM_ALM_ELF_H
#define _UAPI_ASM_ALM_ELF_H

#include <asm/ptrace.h>

#define R_ALM_NONE	0
#define R_ALM_32	1	/* a 4-byte address */
#define R_ALM_LO16	2	/* the lower half of an address, in a `li` */
#define R_ALM_HI16	3	/* the upper half of an address, in a `lih` */
#define R_ALM_REL16	4	/* the distance of a jump, in instructions */

typedef unsigned long elf_greg_t;

#define ELF_NGREG (sizeof(struct user_regs_struct) / sizeof(elf_greg_t))
typedef elf_greg_t elf_gregset_t[ELF_NGREG];

/* The machine has no floating point registers. */
typedef unsigned long elf_fpregset_t;

#endif /* _UAPI_ASM_ALM_ELF_H */
