/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The array of the dot-product unit as a part of each task, in array.c.
 */
#ifndef _ASM_ALM_ARRAY_H
#define _ASM_ALM_ARRAY_H

#include <linux/compiler_types.h>
#include <linux/types.h>

struct pt_regs;
struct task_struct;

/*
 * The array of a program in the frame of a signal: the mark of first use and
 * the six registers, in the order of thread.array.
 */
struct array_context {
	unsigned long	used;
	unsigned long	regs[6];
};

bool array_trap(struct pt_regs *regs);
void array_switch(struct task_struct *prev, struct task_struct *next);
void array_fork(struct task_struct *p);
void array_exec(void);
int array_signal_save(struct array_context __user *ac);
int array_signal_restore(const struct array_context __user *ac);

#endif /* _ASM_ALM_ARRAY_H */
