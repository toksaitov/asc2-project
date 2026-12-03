/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The way into the kernel and back.
 *
 * An exception, a device interrupt and `int` enter the kernel in the same
 * way. The CPU writes nothing to memory. It leaves the trap record in control
 * registers: the address to continue at in `cr1`, the fault address in `cr2`,
 * the flags in `cr4` and the cause in `cr5`. It clears the user and the
 * interrupt flag, so the handler runs in kernel mode with interrupts off.
 *
 * The CPU has two stack pointers. `sp` names the one of the mode the CPU is
 * in, so in a handler it is the kernel's, and the one of the program that was
 * interrupted waits in `cr6`. The kernel's stack pointer is where the kernel
 * left it: at the top of the kernel stack of the task when the task went to
 * user mode, and wherever the kernel was when the trap came in kernel mode.
 * Either way the handler builds its frame right below.
 *
 * The frame is `struct pt_regs` of asm/ptrace.h: the registers and the trap
 * record. While T of `cr0` is set, an exception would overwrite a record that
 * nobody has saved, and the CPU stops with a double fault instead. The CPU
 * sets T on the way in; the handler clears it when the record is in the
 * frame. From there on C does the work: `do_exception`, `do_int` and
 * `do_irq` get the address of the frame.
 *
 * kgdb may put no breakpoint where T is set, since the breakpoint would end
 * in a double fault. The global labels below mark those places for
 * arch/alm/kernel/kgdb.c: each handler from its first instruction to its
 * label `_saved`, and RESTORE_ALL from `restore_all_t` to `restore_all_end`.
 */

#include <linux/linkage.h>
#include <asm/asm-offsets.h>
#include <asm/machine.h>
#include <asm/processor.h>

/*
 * Builds the frame. `r0` is saved first and then carries the control
 * registers, which only a general register can take.
 */
	.macro SAVE_ALL
	sub	PT_SIZE sp
	sr	r0 PT_R0(sp)
	sr	r0 PT_ORIG_R0(sp)
	sr	r1 PT_R1(sp)
	sr	r2 PT_R2(sp)
	sr	r3 PT_R3(sp)
	sr	r4 PT_R4(sp)
	sr	r5 PT_R5(sp)
	sr	r6 PT_R6(sp)
	sr	r7 PT_R7(sp)
	sr	fp PT_FP(sp)
	sr	lr PT_LR(sp)
	mov	cr6 r0
	sr	r0 PT_SP(sp)
	mov	cr1 r0
	sr	r0 PT_IP(sp)
	mov	cr4 r0
	sr	r0 PT_FLAGS(sp)
	mov	cr5 r0
	sr	r0 PT_CAUSE(sp)
	mov	cr2 r0
	sr	r0 PT_ADDR(sp)
	li	KERNEL_CR0 r0
	mov	r0 cr0
	.endm

/*
 * Puts the frame back into the registers and leaves the kernel. The one use
 * of the macro is `ret_from_trap`. Interrupts are off, and T is set again
 * before the trap record goes back into the control registers, so nothing
 * overwrites the record between here and `iret`, which loads `ip` from `cr1`
 * and the flags from `cr4` and clears T. Only a return to a program gives
 * `cr6` a value: the frame of a trap in the kernel does not hold a stack
 * pointer of user mode that is still good. A return to a program that has
 * used the array also sets A, which SAVE_ALL cleared, as array.c says.
 */
	.macro RESTORE_ALL
	mov	cr0 r0
	or	CPU_CTRL_T r0
	mov	r0 cr0
SYM_INNER_LABEL(restore_all_t, SYM_L_GLOBAL)
	lr	PT_IP(sp) r0
	mov	r0 cr1
	lr	PT_FLAGS(sp) r0
	mov	r0 cr4
	test	CPU_FLAG_U r0
	je	_restore_registers
	lr	PT_SP(sp) r0
	mov	r0 cr6
	li	current_task r0
	lr	0(r0) r0
	lr	TASK_THREAD_ARRAY_USED(r0) r0
	cmp	0 r0
	je	_restore_registers
	mov	cr0 r0
	or	CPU_CTRL_A r0
	mov	r0 cr0
_restore_registers:
	lr	PT_R0(sp) r0
	lr	PT_R1(sp) r1
	lr	PT_R2(sp) r2
	lr	PT_R3(sp) r3
	lr	PT_R4(sp) r4
	lr	PT_R5(sp) r5
	lr	PT_R6(sp) r6
	lr	PT_R7(sp) r7
	lr	PT_FP(sp) fp
	lr	PT_LR(sp) lr
	add	PT_SIZE sp
	iret
SYM_INNER_LABEL(restore_all_end, SYM_L_GLOBAL)
	.endm

/*
 * Calls a C function with the address of the frame as its argument. A `call`
 * reaches 128 KB and the function may be farther, so the call goes through a
 * register.
 */
	.macro CALL_WITH_FRAME handler
	push	sp
	li	\handler r0
	call	r0
	add	4 sp
	.endm

/* The exceptions of the CPU, but `int`. */
SYM_CODE_START(handle_exception)
	SAVE_ALL
SYM_INNER_LABEL(handle_exception_saved, SYM_L_GLOBAL)
	CALL_WITH_FRAME do_exception
	jmp	ret_from_trap
SYM_CODE_END(handle_exception)

/* `int`: a system call, if its number is 0x80. */
SYM_CODE_START(handle_int)
	SAVE_ALL
SYM_INNER_LABEL(handle_int_saved, SYM_L_GLOBAL)
	CALL_WITH_FRAME do_int
	jmp	ret_from_trap
SYM_CODE_END(handle_int)

/* An interrupt of a device. */
SYM_CODE_START(handle_irq)
	SAVE_ALL
SYM_INNER_LABEL(handle_irq_saved, SYM_L_GLOBAL)
	CALL_WITH_FRAME do_irq
	jmp	ret_from_trap
SYM_CODE_END(handle_irq)

/*
 * The first instructions of a new task. `copy_thread` has built its kernel
 * stack so that `__switch_to` returns here, with the function of a kernel
 * thread in `r4` and its argument in `r5`, or with 0 in `r4` for a task that
 * goes on as a program. The frame of the task is on the top of the stack, and
 * `r0` is the task that ran before, the value of `__switch_to`.
 *
 * ret_from_fork(prev, fn, fn_arg, regs)
 */
SYM_CODE_START(ret_from_fork_asm)
	push	sp
	push	r5
	push	r4
	push	r0
	li	ret_from_fork r0
	call	r0
	add	16 sp
SYM_INNER_LABEL(ret_from_trap, SYM_L_GLOBAL)
	RESTORE_ALL
SYM_CODE_END(ret_from_fork_asm)

/*
 * struct task_struct *__switch_to(struct task_struct *prev,
 *                                 struct task_struct *next)
 *
 * Leaves the code that runs on the kernel stack of `prev` and continues the
 * code that waits on the kernel stack of `next`.
 *
 * To the caller this is an ordinary function that returns later. A function
 * must keep `r4`-`r7`, `fp` and its return address, and the caller keeps the
 * rest by itself, so these six words are all of the state. They are pushed on
 * the stack of `prev`, whose stack pointer goes to its `thread.sp`. The stack
 * of `next` has the same six words on its top, pushed when `next` called this
 * function, or written by `copy_thread` for a task that has never run. They
 * are popped, and `ret` returns into `next`, with `prev` in `r0`.
 */
SYM_FUNC_START(__switch_to)
	lr	0(sp) r0
	lr	4(sp) r1

	push	lr
	push	fp
	push	r7
	push	r6
	push	r5
	push	r4

	sr	sp TASK_THREAD_SP(r0)
	lr	TASK_THREAD_SP(r1) sp

	li	current_task r2
	sr	r1 0(r2)

	pop	r4
	pop	r5
	pop	r6
	pop	r7
	pop	fp
	pop	lr
	ret
SYM_FUNC_END(__switch_to)
