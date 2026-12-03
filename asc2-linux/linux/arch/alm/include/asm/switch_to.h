/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _ASM_ALM_SWITCH_TO_H
#define _ASM_ALM_SWITCH_TO_H

#include <asm/array.h>

struct task_struct;

/* In entry.S. Returns the task that ran before the caller ran again. */
struct task_struct *__switch_to(struct task_struct *prev,
				struct task_struct *next);

#define switch_to(prev, next, last)			\
do {							\
	array_switch((prev), (next));			\
	(last) = __switch_to((prev), (next));		\
} while (0)

#endif /* _ASM_ALM_SWITCH_TO_H */
