/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The kernel of Alm patches none of its own code while it runs: it has no
 * jump labels, kprobes or static calls that rewrite an instruction. What
 * <linux/text-patching.h> includes this header for, `text_poke_copy()` of
 * `mm/execmem.c`, is its generic version, a `memcpy()`, which is right on a
 * machine whose code is writable and whose cache of instructions empties
 * itself on every trap (see <asm/cache.h>).
 */
#ifndef _ASM_ALM_TEXT_PATCHING_H
#define _ASM_ALM_TEXT_PATCHING_H

#endif /* _ASM_ALM_TEXT_PATCHING_H */
