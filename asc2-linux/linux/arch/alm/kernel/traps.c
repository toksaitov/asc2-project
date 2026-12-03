// SPDX-License-Identifier: GPL-2.0
/*
 * Exceptions and system calls, from entry.S on, and what the kernel prints
 * when it has to stop.
 */

#include <linux/entry-common.h>
#include <linux/extable.h>
#include <linux/init.h>
#include <linux/kallsyms.h>
#include <linux/kernel.h>
#include <linux/printk.h>
#include <linux/sched.h>
#include <linux/sched/debug.h>
#include <linux/sched/signal.h>
#include <linux/sched/task_stack.h>
#include <linux/signal.h>
#include <linux/syscalls.h>
#include <linux/uaccess.h>
#include <asm/array.h>
#include <asm/kgdb.h>
#include <asm/machine.h>
#include <asm/processor.h>
#include <asm/ptrace.h>
#include <asm/syscall.h>
#include <asm/traps.h>
#include <asm/unistd.h>

/* The operand of `int` that stops a program for its debugger, as on x86. */
#define BREAKPOINT_INT	3

void show_regs(struct pt_regs *regs)
{
	show_regs_print_info(KERN_DEFAULT);

	pr_cont("ip: %08lx lr: %08lx sp: %08lx fp: %08lx flags: %08lx\n",
		regs->ip, regs->lr,
		user_mode(regs) ? regs->sp : kernel_stack_pointer(regs),
		regs->fp, regs->flags);
	pr_cont("r0: %08lx r1: %08lx r2: %08lx r3: %08lx\n",
		regs->r0, regs->r1, regs->r2, regs->r3);
	pr_cont("r4: %08lx r5: %08lx r6: %08lx r7: %08lx\n",
		regs->r4, regs->r5, regs->r6, regs->r7);
	pr_cont("cause: %08lx addr: %08lx\n", regs->cause, regs->addr);
}

/*
 * Prints what may be the chain of calls: every word of the stack that is an
 * address of the kernel's code. A word that a function left behind and
 * nobody has overwritten shows too, so the list can name a function that is
 * not in the chain.
 */
void show_stack(struct task_struct *task, unsigned long *sp,
		const char *loglvl)
{
	unsigned long *end;

	if (!task)
		task = current;
	if (!sp) {
		if (task == current)
			asm volatile("mov sp %0" : "=r" (sp));
		else
			sp = (unsigned long *)task->thread.sp;
	}
	end = (unsigned long *)(task_stack_page(task) + THREAD_SIZE);

	printk("%sCall trace:\n", loglvl);
	for (; sp < end; sp++) {
		if (__kernel_text_address(*sp))
			printk("%s [<%08lx>] %pS\n", loglvl, *sp, (void *)*sp);
	}
}

void die(struct pt_regs *regs, const char *str)
{
	static int die_counter;

	oops_enter();
	console_verbose();
	bust_spinlocks(1);

	pr_emerg("%s [#%d]\n", str, ++die_counter);
	show_regs(regs);
	show_stack(current, (unsigned long *)kernel_stack_pointer(regs),
		   KERN_EMERG);

	bust_spinlocks(0);
	add_taint(TAINT_DIE, LOCKDEP_NOW_UNRELIABLE);
	oops_exit();

	if (in_interrupt())
		panic("Fatal exception in interrupt");
	if (panic_on_oops)
		panic("Fatal exception");
	make_task_dead(SIGSEGV);
}

/* Sends the signal of a fault to the program that made it. */
static void fault(struct pt_regs *regs, int signo, int code,
		  unsigned long addr)
{
	irqentry_enter_from_user_mode(regs);
	local_irq_enable();
	force_sig_fault(signo, code, (void __user *)addr);
	local_irq_disable();
	irqentry_exit_to_user_mode(regs);
}

/*
 * A privileged instruction of a program: the first use of the array, which
 * array_trap() grants, or a fault. Either way the kernel enters and leaves as
 * for any exception of a program, so the work that waits on the way back,
 * a signal or a switch, is done before the instruction runs again.
 */
static void privileged(struct pt_regs *regs)
{
	irqentry_enter_from_user_mode(regs);
	local_irq_enable();
	if (!array_trap(regs))
		force_sig_fault(SIGILL, ILL_PRVOPC, (void __user *)regs->ip);
	local_irq_disable();
	irqentry_exit_to_user_mode(regs);
}

/*
 * The signal for each exception of the CPU. The address of the fault is the
 * instruction itself where `addr_is_ip` is set, and the address that the
 * instruction could not access, from `cr2`, where it is not.
 */
static const struct exception {
	const char	*name;
	int		signo;
	int		code;
	bool		addr_is_ip;
} exceptions[CPU_EXCPTS] = {
	[CPU_EXCPT_INVALID_INSTR] = { "Invalid instruction", SIGILL, ILL_ILLOPC, true },
	[CPU_EXCPT_PRIVILEGED]	  = { "Privileged instruction", SIGILL, ILL_PRVOPC, true },
	[CPU_EXCPT_MISALIGNED]	  = { "Misaligned access", SIGBUS, BUS_ADRALN, false },
	[CPU_EXCPT_PAGE_FAULT]	  = { "Page fault", SIGSEGV, SEGV_MAPERR, false },
	[CPU_EXCPT_TLB_MISS]	  = { "TLB miss", SIGSEGV, SEGV_MAPERR, false },
	[CPU_EXCPT_BUS_ERROR]	  = { "Bus error", SIGBUS, BUS_ADRERR, false },
	[CPU_EXCPT_INT]		  = { "Unexpected int", SIGILL, ILL_ILLTRP, true },
	[CPU_EXCPTS - 1]	  = { "Unexpected exception", SIGILL, ILL_ILLTRP, true },
};

/*
 * An exception of the CPU, from `handle_exception` of entry.S. A program
 * gets a signal. One in the kernel ends the task that ran, or the kernel,
 * unless the instruction has an entry in the exception table: it then reads
 * or writes for a program, and the kernel goes on at the other address of
 * the entry. An invalid instruction in the kernel goes to kgdb first: when
 * it is a breakpoint of kgdb, kgdb_trap() takes it and nothing else is done.
 */
asmlinkage __visible void do_exception(struct pt_regs *regs)
{
	const struct exception *excpt = &exceptions[regs_vector(regs) % CPU_EXCPTS];
	const struct exception_table_entry *fixup;

	if (!user_mode(regs)) {
		if (regs_vector(regs) == CPU_EXCPT_INVALID_INSTR && kgdb_trap(regs))
			return;
		fixup = search_exception_tables(regs->ip);
		if (fixup) {
			regs->ip = fixup->fixup;
			return;
		}
		die(regs, excpt->name);
	}

	if (regs_vector(regs) == CPU_EXCPT_PRIVILEGED) {
		privileged(regs);
		return;
	}
	fault(regs, excpt->signo, excpt->code,
	      excpt->addr_is_ip ? regs->ip : regs->addr);
}

/*
 * A system call. The number is in `r7`, the arguments are in `r0` to `r5`,
 * and the result goes to `r0`. The frame is the home of all of them, so a
 * call that is traced or made again finds them there. restart_syscall that
 * the kernel has put in `r7` for the call it continues gives the number of
 * that call back; one that the program makes itself leaves `r7` as it is.
 */
static void do_syscall(struct pt_regs *regs)
{
	long nr;

	regs->orig_r0 = regs->r0;
	regs->r0 = -ENOSYS;

	nr = syscall_enter_from_user_mode(regs, regs->r7);
	if (nr >= 0 && nr < NR_syscalls) {
		syscall_fn_t fn = sys_call_table[nr];

		regs->r0 = fn(regs->orig_r0, regs->r1, regs->r2, regs->r3,
			      regs->r4, regs->r5);
	}
	if (nr == __NR_restart_syscall && current->thread.restart_pending) {
		current->thread.restart_pending = 0;
		regs->r7 = current->thread.restart_r7;
	}

	syscall_exit_to_user_mode(regs);
}

/*
 * `int`, from `handle_int` of entry.S. The CPU continues after the
 * instruction, and its operand is in the cause.
 */
asmlinkage __visible void do_int(struct pt_regs *regs)
{
	if (!user_mode(regs))
		die(regs, exceptions[CPU_EXCPT_INT].name);

	switch (regs_int_number(regs)) {
	case SYSCALL_INT:
		do_syscall(regs);
		break;
	case BREAKPOINT_INT:
		fault(regs, SIGTRAP, TRAP_BRKPT, regs->ip - CPU_INST_SIZE);
		break;
	default:
		fault(regs, SIGILL, ILL_ILLTRP, regs->ip - CPU_INST_SIZE);
		break;
	}
}

/* head.S has filled the interrupt vector table before any C code ran. */
void __init trap_init(void)
{
}
