/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The trap frame: the words that entry.S pushes on the kernel stack on every
 * interrupt, exception and system call, with the word pushed last as the
 * first field. PT_* of asm-offsets.c are the offsets of the fields for
 * entry.S, which must push in the reverse of this order.
 */
#ifndef _ASM_ALM_PTRACE_H
#define _ASM_ALM_PTRACE_H

#include <uapi/asm/ptrace.h>
#include <asm/machine.h>

#ifndef __ASSEMBLER__

struct pt_regs {
	unsigned long r0;
	unsigned long r1;
	unsigned long r2;
	unsigned long r3;
	unsigned long r4;
	unsigned long r5;
	unsigned long r6;
	unsigned long r7;
	unsigned long fp;
	/*
	 * `cr6`, the stack pointer of user mode. Code of the kernel that was
	 * interrupted had its stack pointer at the address above this frame.
	 */
	unsigned long sp;
	unsigned long lr;
	/* The trap record of the CPU: `cr1`, `cr4`, `cr5` and `cr2`. */
	unsigned long ip;
	unsigned long flags;
	unsigned long cause;
	unsigned long addr;
	/*
	 * `r0` as a program had it when it made a system call: its first
	 * argument, which the result of the call replaces in `r0`. A call
	 * that is made again after a signal needs it back.
	 */
	unsigned long orig_r0;
};

#define user_mode(regs)			(((regs)->flags & CPU_FLAG_U) != 0)
#define regs_irqs_disabled(regs)	(((regs)->flags & CPU_FLAG_I) == 0)

#define instruction_pointer(regs)	((regs)->ip)
#define user_stack_pointer(regs)	((regs)->sp)
#define kernel_stack_pointer(regs)	((unsigned long)((regs) + 1))
#define frame_pointer(regs)		((regs)->fp)
#define profile_pc(regs)		instruction_pointer(regs)

static inline void instruction_pointer_set(struct pt_regs *regs,
					   unsigned long val)
{
	regs->ip = val;
}

static inline long regs_return_value(struct pt_regs *regs)
{
	return regs->r0;
}

/* The vector that the CPU took to enter the kernel. */
static inline unsigned long regs_vector(struct pt_regs *regs)
{
	return regs->cause & CPU_CAUSE_VEC_MASK;
}

/* The operand of the `int` that entered the kernel. */
static inline unsigned long regs_int_number(struct pt_regs *regs)
{
	return (regs->cause >> CPU_CAUSE_INT_SHIFT) & 0xff;
}

#endif /* __ASSEMBLER__ */

#endif /* _ASM_ALM_PTRACE_H */
