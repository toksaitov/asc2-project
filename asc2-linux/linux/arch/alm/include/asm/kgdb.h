/* SPDX-License-Identifier: GPL-2.0 */
/*
 * kgdb on Alm: the register file that GDB sees and the breakpoint word.
 *
 * GDB numbers the thirteen registers of Alm as asc.h does: r0-r7, fp, sp,
 * lr, ip and flags. The control registers and the registers of the
 * dot-product unit follow in the numbers of the target description, which
 * arch/alm/kernel/kgdb.c reads one at a time with the packet 'p'.
 */

#ifndef _ASM_ALM_KGDB_H
#define _ASM_ALM_KGDB_H

#ifdef __KERNEL__

#define GDB_SIZEOF_REG		sizeof(unsigned long)

/* The thirteen registers that 'g' and 'G' carry. */
#define ALM_GDB_CORE_REGS	13
#define NUMREGBYTES		(ALM_GDB_CORE_REGS * GDB_SIZEOF_REG)

#define BUFMAX			2048
static_assert(BUFMAX > NUMREGBYTES,
	      "As per KGDB documentation, BUFMAX must be larger than NUMREGBYTES");

/* An invalid instruction: the CPU raises exception 0 at its address. */
#define BREAK_INSTR_SIZE	4
#define CACHE_FLUSH_IS_SAFE	1

/* What the stub answers to qSupported. */
#define kgdb_arch_gdb_stub_feature	alm_gdb_stub_feature

#ifndef __ASSEMBLER__

struct pt_regs;

extern const char alm_gdb_stub_feature[];
extern unsigned long kgdb_compiled_break;

void arch_kgdb_breakpoint(void);

#ifdef CONFIG_KGDB
int kgdb_trap(struct pt_regs *regs);
#else
static inline int kgdb_trap(struct pt_regs *regs)
{
	return 0;
}
#endif

#endif /* !__ASSEMBLER__ */

#endif /* __KERNEL__ */

#endif /* _ASM_ALM_KGDB_H */
