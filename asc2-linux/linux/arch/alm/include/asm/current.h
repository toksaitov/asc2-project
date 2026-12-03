/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The task that runs. The machine has one CPU, so it is one variable, which
 * `__switch_to` sets.
 */
#ifndef _ASM_ALM_CURRENT_H
#define _ASM_ALM_CURRENT_H

#ifndef __ASSEMBLER__

#include <linux/compiler.h>

struct task_struct;

extern struct task_struct *current_task;

static __always_inline struct task_struct *get_current(void)
{
	return current_task;
}

#define current get_current()

#endif /* __ASSEMBLER__ */

#endif /* _ASM_ALM_CURRENT_H */
