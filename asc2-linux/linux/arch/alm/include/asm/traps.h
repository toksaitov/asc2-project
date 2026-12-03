/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The C functions that entry.S calls, each with the address of the trap
 * frame, and the function that stops a task on a fault of the kernel.
 */
#ifndef _ASM_ALM_TRAPS_H
#define _ASM_ALM_TRAPS_H

#include <linux/linkage.h>

struct pt_regs;
struct task_struct;

asmlinkage void do_exception(struct pt_regs *regs);
asmlinkage void do_int(struct pt_regs *regs);
asmlinkage void do_irq(struct pt_regs *regs);
asmlinkage void ret_from_fork(struct task_struct *prev, int (*fn)(void *),
			      void *fn_arg, struct pt_regs *regs);

/* In entry.S. Where `__switch_to` returns to in a task that has never run. */
asmlinkage void ret_from_fork_asm(void);

void die(struct pt_regs *regs, const char *str) __noreturn;

#endif /* _ASM_ALM_TRAPS_H */
