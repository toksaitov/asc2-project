/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The first instructions of the kernel.
 *
 * The loader in the boot ROM has read the kernel from the disk into RAM and
 * jumps here, to the first word of the image, in kernel mode with interrupts
 * and translation off, and with
 *
 *     r0  the amount of RAM in bytes,
 *     r1  the address of the command line, a string that a zero byte ends,
 *         or 0 if there is none.
 *
 * C code needs a stack, zeros in the variables that have no starting value,
 * and somewhere to go when the CPU traps. The command line is copied before
 * anything is cleared, since the loader may leave it anywhere. Then
 * `start_kernel` runs.
 */

#include <linux/init.h>
#include <linux/linkage.h>
#include <asm/asm-offsets.h>
#include <asm/machine.h>
#include <asm/page.h>
#include <asm/processor.h>

	__HEAD
SYM_CODE_START(_start)
	cli

	/*
	 * The control register: no translation, the trap record free, the
	 * cache of instructions on, and fetches of "the next word", which
	 * need no address on the bus.
	 */
	li	KERNEL_CR0 r2
	mov	r2 cr0

	/* The stack of the first task, `init_task`, from its top down. */
	li	init_thread_union r2
	li	_THREAD_SIZE r3
	add	r3 r2
	mov	r2 sp

	/*
	 * The command line, into `boot_command_line`, which has its place
	 * in the image. A line that is too long loses its end.
	 */
	li	boot_command_line r2
	li	_COMMAND_LINE_SIZE r3
	cmp	0 r1
	je	_cmdline_end
_cmdline_next:
	sub	1 r3
	je	_cmdline_end
	lrbu	0(r1) r4
	cmp	0 r4
	je	_cmdline_end
	srb	r4 0(r2)
	add	1 r1
	add	1 r2
	jmp	_cmdline_next
_cmdline_end:
	li	0 r4
	srb	r4 0(r2)

	/*
	 * The linker starts and ends the variables without a value at a
	 * multiple of 4, so they are cleared a word at a time.
	 */
	li	__bss_start r2
	li	__bss_stop r3
	li	0 r4
_zero_next:
	cmp	r3 r2
	jae	_zero_end
	sr	r4 0(r2)
	add	4 r2
	jmp	_zero_next
_zero_end:

	/* The amount of RAM, for `setup_arch`. */
	li	loader_ram_size r2
	sr	r0 0(r2)

	/*
	 * The interrupt vector table: 256 addresses of handlers from the
	 * physical address 0 on. The vectors below `CPU_EXCPTS` are the
	 * exceptions of the CPU, one of them the `int` instruction. The rest
	 * are the lines of the interrupt controller, wherever its driver
	 * puts them.
	 */
	li	PAGE_OFFSET r2
	li	handle_exception r3
	li	0 r4
_exception_next:
	sr	r3 0(r2)
	add	4 r2
	add	1 r4
	cmp	CPU_EXCPTS r4
	jb	_exception_next
	li	handle_irq r3
_irq_next:
	sr	r3 0(r2)
	add	4 r2
	add	1 r4
	cmp	IVT_VECTORS r4
	jb	_irq_next
	li	PAGE_OFFSET r2
	li	handle_int r3
	sr	r3 IVT_INT(r2)

	/* `start_kernel` does not return. */
	li	start_kernel r0
	call	r0
_stop:
	cli
	hlt
	jmp	_stop
SYM_CODE_END(_start)
