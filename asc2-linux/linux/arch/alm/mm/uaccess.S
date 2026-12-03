/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The instructions of the kernel that read and write the memory of a
 * program. asm/uaccess.h tells what they are for.
 *
 * A function here keeps the number of bytes that are left in `r2`, and
 * counts a byte or a word only when it is stored. An access of the
 * program's memory may fault, and when the kernel cannot repair the fault,
 * the function goes on at its end, where the number that is left is its
 * result. So every such instruction has the end as its other address in
 * the exception table.
 *
 * A word is read or written only at a multiple of 4: the CPU refuses any
 * other address for a word, and a word at a multiple of 4 lies in one page.
 */

#include <linux/linkage.h>
#include <asm/asm-extable.h>

/*
 * unsigned long __copy_user(void *to, const void *from, unsigned long n)
 *
 * Copies `n` bytes by words if both addresses allow it, and the rest, or
 * all, by bytes. One of the two addresses is the program's.
 */
SYM_FUNC_START(__copy_user)
	lr	0(sp) r0
	lr	4(sp) r1
	lr	8(sp) r2

	mov	r0 r3
	or	r1 r3
	test	3 r3
	jne	_copy_bytes
_copy_words:
	cmp	4 r2
	jb	_copy_bytes
_copy_word_load:
	lr	0(r1) r3
_copy_word_store:
	sr	r3 0(r0)
	add	4 r0
	add	4 r1
	sub	4 r2
	jmp	_copy_words
_copy_bytes:
	cmp	0 r2
	je	_copy_end
_copy_byte_load:
	lrbu	0(r1) r3
_copy_byte_store:
	srb	r3 0(r0)
	add	1 r0
	add	1 r1
	sub	1 r2
	jmp	_copy_bytes
_copy_end:
	mov	r2 r0
	ret
SYM_FUNC_END(__copy_user)

	_ASM_EXTABLE(_copy_word_load, _copy_end)
	_ASM_EXTABLE(_copy_word_store, _copy_end)
	_ASM_EXTABLE(_copy_byte_load, _copy_end)
	_ASM_EXTABLE(_copy_byte_store, _copy_end)

/*
 * unsigned long __clear_user(void *to, unsigned long n)
 *
 * Sets `n` bytes of the program to zero, by words if the address allows it.
 */
SYM_FUNC_START(__clear_user)
	lr	0(sp) r0
	lr	4(sp) r2
	li	0 r3

	test	3 r0
	jne	_clear_bytes
_clear_words:
	cmp	4 r2
	jb	_clear_bytes
_clear_word_store:
	sr	r3 0(r0)
	add	4 r0
	sub	4 r2
	jmp	_clear_words
_clear_bytes:
	cmp	0 r2
	je	_clear_end
_clear_byte_store:
	srb	r3 0(r0)
	add	1 r0
	sub	1 r2
	jmp	_clear_bytes
_clear_end:
	mov	r2 r0
	ret
SYM_FUNC_END(__clear_user)

	_ASM_EXTABLE(_clear_word_store, _clear_end)
	_ASM_EXTABLE(_clear_byte_store, _clear_end)
