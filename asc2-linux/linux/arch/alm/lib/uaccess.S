/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The copies to and from the memory of a program, one byte at a time. Every
 * access to that memory is listed in `__ex_table` with the label `_done` as
 * its fixup: when it faults, do_exception continues there, and the function
 * returns the number of bytes that are left. The arguments are on the
 * stack, the first at 0(sp); r0-r3 are the caller's to keep.
 */

#include <linux/linkage.h>

/* An entry of the table: the instruction that may fault and its fixup. */
	.macro USER insn
1:	\insn
	.section __ex_table, "a"
	.long	1b, _done
	.previous
	.endm

	.text

/* unsigned long __copy_user(void *to, const void *from, unsigned long n) */
SYM_FUNC_START(__copy_user)
	lr	0(sp) r0
	lr	4(sp) r1
	lr	8(sp) r2
_copy_loop:
	cmp	0x0 r2
	je	_done
	USER	"lrb 0(r1) r3"
	USER	"srb r3 0(r0)"
	add	1 r0
	add	1 r1
	sub	1 r2
	jmp	_copy_loop
SYM_FUNC_END(__copy_user)

/* unsigned long __clear_user(void __user *to, unsigned long n) */
SYM_FUNC_START(__clear_user)
	lr	0(sp) r0
	lr	4(sp) r2
	li	0x0 r3
_clear_loop:
	cmp	0x0 r2
	je	_done
	USER	"srb r3 0(r0)"
	add	1 r0
	sub	1 r2
	jmp	_clear_loop
SYM_FUNC_END(__clear_user)

/* Both functions end here, with the count of the bytes left in r2. */
_done:
	mov	r2 r0
	ret
