/* SPDX-License-Identifier: GPL-2.0 */
/*
 * An entry of the exception table, in an assembly file: the address of an
 * instruction that may fault on an address that a program has given, and
 * the address at which the kernel goes on when the fault cannot be
 * repaired. The entries are `struct exception_table_entry` of
 * asm-generic/extable.h, and mm/extable.c looks them up.
 */
#ifndef _ASM_ALM_ASM_EXTABLE_H
#define _ASM_ALM_ASM_EXTABLE_H

#define _ASM_EXTABLE(insn, fixup)		\
	.pushsection __ex_table, "a" ;		\
	.long insn ;				\
	.long fixup ;				\
	.popsection

#endif /* _ASM_ALM_ASM_EXTABLE_H */
