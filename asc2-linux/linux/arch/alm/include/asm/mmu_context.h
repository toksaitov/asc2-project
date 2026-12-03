/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The address space of the task that runs.
 *
 * With the MMU each program has its own top table, and the chip reads the
 * one that `cr3` names. A switch to a task of another program writes `cr3`,
 * which also empties the TLB: the chip does not tag a translation with its
 * address space. A thread of the kernel has no tables of its own and runs
 * on those of the task before it, in the kernel's window.
 *
 * Without the MMU all tasks share the one address space of physical memory,
 * and a switch changes nothing of it.
 */
#ifndef _ASM_ALM_MMU_CONTEXT_H
#define _ASM_ALM_MMU_CONTEXT_H

#ifdef CONFIG_MMU

#include <linux/mm_types.h>
#include <asm/page.h>
#include <asm/tlbflush.h>

struct task_struct;

static inline void switch_mm(struct mm_struct *prev, struct mm_struct *next,
			     struct task_struct *tsk)
{
	if (prev != next)
		write_cr3(__pa(next->pgd));
}

#include <asm-generic/mm_hooks.h>
#include <asm-generic/mmu_context.h>

#else /* CONFIG_MMU */

#include <asm-generic/nommu_context.h>

#endif /* CONFIG_MMU */

#endif /* _ASM_ALM_MMU_CONTEXT_H */
