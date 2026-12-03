/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The common entry code of kernel/entry asks each architecture what it adds
 * on the way in and out of the kernel. Alm adds nothing.
 */
#ifndef _ASM_ALM_ENTRY_COMMON_H
#define _ASM_ALM_ENTRY_COMMON_H

#include <linux/compiler.h>
#include <asm/ptrace.h>

/* A handler of an interrupt runs on the kernel stack of the task it met. */
static __always_inline bool on_thread_stack(void)
{
	return true;
}

#endif /* _ASM_ALM_ENTRY_COMMON_H */
