/* SPDX-License-Identifier: GPL-2.0 */
/*
 * What the kernel keeps of the CPU for each task.
 */
#ifndef _ASM_ALM_PROCESSOR_H
#define _ASM_ALM_PROCESSOR_H

#include <linux/const.h>
#include <asm/machine.h>
#include <asm/ptrace.h>

/*
 * A program may use the lower half of the addresses. The upper half is the
 * kernel's window, which raises a bus error in user mode.
 */
#define TASK_SIZE	_AC(0x80000000, UL)
#define STACK_TOP	TASK_SIZE
#define STACK_TOP_MAX	STACK_TOP

/*
 * The control register `cr0` while the kernel and its programs run: no
 * translation, the trap record free, the cache of instructions on, and
 * fetches of "the next word", which need no address on the bus.
 */
#define KERNEL_CR0	CPU_CTRL_C

#ifndef __ASSEMBLER__

struct task_struct;

/*
 * The stack pointer of a task that does not run. The rest of what the task
 * needs to go on is on its kernel stack, where `__switch_to` pushed it, but
 * for the registers of the array, which array.c keeps here.
 */
struct thread_struct {
	unsigned long sp;
	/*
	 * A system call that goes on as restart_syscall, which takes `r7`.
	 * restart_pending is set from the moment the kernel puts the number of
	 * restart_syscall in `r7` until that call is made, and the program then
	 * gets restart_r7, the number of the call that goes on, back in `r7`.
	 */
	unsigned long restart_r7;
	int restart_pending;
	/*
	 * Set by the first instruction of the program on the array; cleared at
	 * `exec`, and by the return from a signal handler that made the first
	 * use. The registers `w0` to `w2` and `x0` to `x2` are in array while
	 * the task does not run.
	 */
	int array_used;
	unsigned long array[6];
};

#define INIT_THREAD	{ }

/* The trap frame of a program is the top of the kernel stack of its task. */
#define task_pt_regs(tsk) \
	((struct pt_regs *)(task_stack_page(tsk) + THREAD_SIZE) - 1)

#define KSTK_EIP(tsk)	(task_pt_regs(tsk)->ip)
#define KSTK_ESP(tsk)	(task_pt_regs(tsk)->sp)

#define cpu_relax()	barrier()

void start_thread(struct pt_regs *regs, unsigned long ip, unsigned long sp);
unsigned long __get_wchan(struct task_struct *p);

#endif /* __ASSEMBLER__ */

#endif /* _ASM_ALM_PROCESSOR_H */
