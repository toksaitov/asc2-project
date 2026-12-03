/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The caches of the machine that the kernel must mind. There is one: the
 * chip keeps instructions that it has fetched, by their addresses as the
 * program sees them, and does not notice a write to memory.
 *
 * The chip empties this cache on every interrupt and exception, on `int`
 * and `iret`, and on a write to a control register. A program runs its
 * first instruction after an `iret`, and so does a program whose pages have
 * changed, so nothing that the kernel does to the pages of a program needs
 * a flush, and the functions for them are the empty ones of asm-generic.
 *
 * What is left is code that the kernel writes and then runs itself with no
 * trap between: flush_icache_range() writes a control register for it.
 */
#ifndef _ASM_ALM_CACHEFLUSH_H
#define _ASM_ALM_CACHEFLUSH_H

/*
 * The register is `cr6`, the stack pointer of user mode, which gets the
 * value that it has. Nothing in the kernel reads `cr6` between the two
 * instructions: a return to a program loads it from the trap frame.
 */
static inline void flush_icache_range(unsigned long start, unsigned long end)
{
	unsigned long usp;

	asm volatile("mov cr6 %0\n\tmov %0 cr6" : "=&r" (usp) : : "memory");
}
#define flush_icache_range flush_icache_range

/* The instructions of a program: it runs them after an `iret`. */
#define flush_icache_user_range(start, end)	do { } while (0)

#include <asm-generic/cacheflush.h>

#endif /* _ASM_ALM_CACHEFLUSH_H */
