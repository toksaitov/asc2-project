/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The part of a task that the entry code reads. It is the first member of
 * `struct task_struct`, so a pointer to the task is a pointer to it.
 */
#ifndef _ASM_ALM_THREAD_INFO_H
#define _ASM_ALM_THREAD_INFO_H

#include <asm/page.h>

/* A kernel stack is two pages. */
#define THREAD_SIZE_ORDER	1
#define THREAD_SIZE		(PAGE_SIZE << THREAD_SIZE_ORDER)

#ifndef __ASSEMBLER__

struct thread_info {
	unsigned long	flags;		/* TIF_* below */
	unsigned long	syscall_work;	/* SYSCALL_WORK_* of the entry code */
	int		preempt_count;	/* 0 if the task may be preempted */
};

#define INIT_THREAD_INFO(tsk)			\
{						\
	.flags		= 0,			\
	.preempt_count	= INIT_PREEMPT_COUNT,	\
}

#endif /* __ASSEMBLER__ */

#define HAVE_TIF_RESTORE_SIGMASK

#include <asm-generic/thread_info_tif.h>

#endif /* _ASM_ALM_THREAD_INFO_H */
