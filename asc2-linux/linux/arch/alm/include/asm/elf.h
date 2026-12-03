/* SPDX-License-Identifier: GPL-2.0 */
/*
 * What an ELF file for Alm looks like: 32 bits, the low byte first, the
 * machine number 0xa5c2.
 */
#ifndef _ASM_ALM_ELF_H
#define _ASM_ALM_ELF_H

#include <uapi/asm/elf.h>
#include <linux/elf-em.h>

#define ELF_CLASS	ELFCLASS32
#define ELF_DATA	ELFDATA2LSB
#define ELF_ARCH	EM_ALM

#define elf_check_arch(x)	((x)->e_machine == EM_ALM)

#define ELF_EXEC_PAGESIZE	PAGE_SIZE
#define ELF_ET_DYN_BASE		(TASK_SIZE / 3 * 2)

/* The registers of a program are the first fields of its trap frame. */
#define ELF_CORE_COPY_REGS(dest, regs) \
	memcpy(&(dest), (regs), sizeof(struct user_regs_struct));

#define ELF_HWCAP	(0)
#define ELF_PLATFORM	(NULL)

#endif /* _ASM_ALM_ELF_H */
