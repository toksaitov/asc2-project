// SPDX-License-Identifier: GPL-2.0
/*
 * Tasks: how one starts, how the CPU waits when none has work, and how the
 * machine stops.
 */

#include <linux/cpu.h>
#include <linux/entry-common.h>
#include <linux/kernel.h>
#include <linux/pm.h>
#include <linux/ptrace.h>
#include <linux/reboot.h>
#include <linux/sched.h>
#include <linux/sched/debug.h>
#include <linux/sched/task.h>
#include <linux/sched/task_stack.h>
#include <linux/string.h>
#include <asm/array.h>
#include <asm/machine.h>
#include <asm/processor.h>
#include <asm/ptrace.h>
#include <asm/switch_to.h>
#include <asm/traps.h>

struct task_struct *current_task = &init_task;
EXPORT_SYMBOL(current_task);

void (*pm_power_off)(void);
EXPORT_SYMBOL(pm_power_off);

/*
 * The six words that `__switch_to` of entry.S pops on the stack of the task
 * that it continues, in the order of the pops.
 */
struct switch_frame {
	unsigned long r4;
	unsigned long r5;
	unsigned long r6;
	unsigned long r7;
	unsigned long fp;
	unsigned long lr;
};

/*
 * Builds the kernel stack of a new task: the trap frame on the top and below
 * it the words of a task that has called `__switch_to`, whose return address
 * is `ret_from_fork_asm`.
 *
 * A kernel thread gets its function and the argument in `r4` and `r5`, which
 * `__switch_to` restores. A program gets a copy of the frame of its parent,
 * with 0 in `r0`, the result of the call that made it, and with its own
 * stack if the parent gave one.
 */
int copy_thread(struct task_struct *p, const struct kernel_clone_args *args)
{
	struct pt_regs *regs = task_pt_regs(p);
	struct switch_frame *frame = (struct switch_frame *)regs - 1;

	memset(frame, 0, sizeof(*frame));
	frame->lr = (unsigned long)ret_from_fork_asm;

	if (unlikely(args->fn)) {
		memset(regs, 0, sizeof(*regs));
		frame->r4 = (unsigned long)args->fn;
		frame->r5 = (unsigned long)args->fn_arg;
		p->thread.array_used = 0;
	} else {
		*regs = *current_pt_regs();
		regs->r0 = 0;
		if (args->stack)
			regs->sp = args->stack;
		array_fork(p);
	}

	p->thread.sp = (unsigned long)frame;
	return 0;
}

/*
 * The first C code of a new task, from `ret_from_fork_asm` of entry.S. A
 * kernel thread runs its function here. The function returns only when the
 * thread has become a program with `kernel_execve`, and the thread then
 * leaves the kernel through its frame as any program does.
 */
asmlinkage __visible void ret_from_fork(struct task_struct *prev,
					int (*fn)(void *), void *fn_arg,
					struct pt_regs *regs)
{
	schedule_tail(prev);

	if (unlikely(fn))
		fn(fn_arg);

	syscall_exit_to_user_mode(regs);
}

/*
 * Makes the frame that of a program about to run its first instruction, in
 * user mode with interrupts on.
 */
void start_thread(struct pt_regs *regs, unsigned long ip, unsigned long sp)
{
	memset(regs, 0, sizeof(*regs));
	regs->ip = ip;
	regs->sp = sp;
	regs->flags = CPU_FLAG_U | CPU_FLAG_I;
}

/*
 * A new program has no system call that goes on as restart_syscall and has
 * not used the array.
 */
void flush_thread(void)
{
	current->thread.restart_pending = 0;
	array_exec();
}

/* The place in the kernel where a task that sleeps called the scheduler. */
unsigned long __get_wchan(struct task_struct *p)
{
	struct switch_frame *frame = (struct switch_frame *)p->thread.sp;

	return frame->lr;
}

/*
 * Waits for an interrupt. An interrupt may arrive between `sti` and `hlt`;
 * the CPU then halts after the handler and sleeps until the next interrupt,
 * which the tick brings at the latest.
 */
void arch_cpu_idle(void)
{
	asm volatile("sti\n\thlt\n\tcli" : : : "memory");
}

/* No interrupt wakes a CPU that has halted with interrupts off. */
void machine_halt(void)
{
	local_irq_disable();
	for (;;)
		asm volatile("hlt");
}

void machine_power_off(void)
{
	machine_halt();
}

/* The machine has no register that resets it. */
void machine_restart(char *cmd)
{
	machine_halt();
}
