/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The instructions that test/kgdb/run.sh steps through with GDB: one of each
 * kind that kgdb's single step computes a target for, and the save and the
 * restore of the interrupt flag. Nothing calls them: GDB sets ip to
 * kgdb_steps or kgdb_irqs at a stop, steps, and puts the registers back.
 * The offsets in the comments are those the test expects.
 */

#include <linux/linkage.h>
#include <asm/machine.h>

	.section .text

SYM_FUNC_START(kgdb_steps)
	# 0: sets Z, 4: not taken, 8: taken
	cmp	r0 r0
	jne	_steps_stop
	je	_steps_jump
_steps_stop:
	hlt
	# 16: an indirect jump to 32
_steps_jump:
	mov	ip r1
	add	16 r1
	jmp	r1
	hlt
	# 32: a call, and the ret back to 36
	call	_steps_sub
	# 36: pop ip, to 56
	mov	ip r2
	add	20 r2
	push	r2
	pop	ip
	hlt
	# 56: a call to itself; 60 and 64 for the breakpoints; 68: refused
_steps_self:
	call	_steps_self
	nop
	nop
	iret
_steps_sub:
	ret
SYM_FUNC_END(kgdb_steps)

/*
 * arch_local_irq_save() and arch_local_irq_restore() of asm/irqflags.h, then
 * a wait of two million instructions, 64 periods of the timer on the
 * emulator. GDB steps over the save and cli at a stop with interrupts on and
 * continues: the restore sets I again, and an interrupt comes after the sti.
 */
SYM_FUNC_START(kgdb_irqs)
	# 0: the save, 4: cli
	mov	flags r0
	cli
	# 8: the restore, with the sti at 16
	test	CPU_FLAG_I r0
	je	_irqs_wait
	sti
	# 20: the wait
_irqs_wait:
	li	0x100000 r1
_irqs_loop:
	sub	1 r1
	jne	_irqs_loop
	# 36: the end
	nop
SYM_FUNC_END(kgdb_irqs)
