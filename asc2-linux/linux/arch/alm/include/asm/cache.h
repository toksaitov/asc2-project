/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The chip has no cache of data. Its cache of instructions holds lines of
 * eight words and is emptied on every interrupt and exception, on `int` and
 * `iret`, and on a write to a control register, so code that the kernel has
 * loaded for a program is fetched anew when the program runs. Code that the
 * kernel writes and runs itself with no trap between is flushed by
 * flush_icache_range() of <asm/cacheflush.h>.
 */
#ifndef _ASM_ALM_CACHE_H
#define _ASM_ALM_CACHE_H

#define L1_CACHE_SHIFT	5
#define L1_CACHE_BYTES	(1 << L1_CACHE_SHIFT)

#endif /* _ASM_ALM_CACHE_H */
