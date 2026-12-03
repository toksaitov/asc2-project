/* SPDX-License-Identifier: GPL-2.0 */
/*
 * A system call as the trap frame holds it: `int 0x80` with the number in
 * `r7`, the arguments in `r0` to `r5` and the result in `r0`.
 */
#ifndef _ASM_ALM_SYSCALL_H
#define _ASM_ALM_SYSCALL_H

#include <linux/err.h>
#include <linux/sched.h>
#include <uapi/linux/audit.h>
#include <asm/ptrace.h>

/* The number that `int` takes for a system call. */
#define SYSCALL_INT	0x80

typedef long (*syscall_fn_t)(unsigned long, unsigned long, unsigned long,
			     unsigned long, unsigned long, unsigned long);

extern void * const sys_call_table[];

static inline int syscall_get_nr(struct task_struct *task,
				 struct pt_regs *regs)
{
	return regs->r7;
}

static inline void syscall_set_nr(struct task_struct *task,
				  struct pt_regs *regs, int nr)
{
	regs->r7 = nr;
}

static inline void syscall_rollback(struct task_struct *task,
				    struct pt_regs *regs)
{
	regs->r0 = regs->orig_r0;
}

static inline long syscall_get_error(struct task_struct *task,
				     struct pt_regs *regs)
{
	return IS_ERR_VALUE(regs->r0) ? regs->r0 : 0;
}

static inline long syscall_get_return_value(struct task_struct *task,
					    struct pt_regs *regs)
{
	return regs->r0;
}

static inline void syscall_set_return_value(struct task_struct *task,
					    struct pt_regs *regs,
					    int error, long val)
{
	regs->r0 = error ? error : val;
}

static inline void syscall_get_arguments(struct task_struct *task,
					 struct pt_regs *regs,
					 unsigned long *args)
{
	args[0] = regs->orig_r0;
	args[1] = regs->r1;
	args[2] = regs->r2;
	args[3] = regs->r3;
	args[4] = regs->r4;
	args[5] = regs->r5;
}

static inline void syscall_set_arguments(struct task_struct *task,
					 struct pt_regs *regs,
					 const unsigned long *args)
{
	regs->orig_r0 = args[0];
	regs->r1 = args[1];
	regs->r2 = args[2];
	regs->r3 = args[3];
	regs->r4 = args[4];
	regs->r5 = args[5];
}

/*
 * A trap frame of a system call holds the cause of `int 0x80`. A call that
 * the frame no longer stands for, because a handler has run, the frame holds
 * the registers of another moment, or the result is a word of memory that
 * may look like an ERESTART code, has the cause cleared, so that it is not
 * made again.
 */
static inline bool in_syscall(struct pt_regs *regs)
{
	return regs_vector(regs) == CPU_EXCPT_INT &&
	       regs_int_number(regs) == SYSCALL_INT;
}

static inline void forget_syscall(struct pt_regs *regs)
{
	regs->cause = 0;
}

static inline int syscall_get_arch(struct task_struct *task)
{
	return AUDIT_ARCH_ALM;
}

static inline bool arch_syscall_is_vdso_sigreturn(struct pt_regs *regs)
{
	return false;
}

#endif /* _ASM_ALM_SYSCALL_H */
