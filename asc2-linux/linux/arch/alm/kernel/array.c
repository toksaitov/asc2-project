// SPDX-License-Identifier: GPL-2.0
/*
 * The array of the dot-product unit as a part of each program.
 *
 * The array has six registers, `w0` to `w2` and `x0` to `x2`, that `dotv`,
 * `dotm`, `learn` and `xsh` work on and that `mov` reads and writes. A program
 * may use them only while the A bit of `cr0` is set; otherwise each of these
 * instructions raises the privileged instruction exception and does nothing.
 * The kernel itself may always use them.
 *
 * Most programs never use the array, so a task gets it on first use, as the
 * FPU of x86 is given with the TS bit of `cr0`. A program starts unmarked and
 * runs with A clear. Its first instruction on the array traps; array_trap()
 * marks the task, loads its registers, zero for a new program, and returns to
 * the same instruction. From then on, the return to the program in entry.S
 * sets A for a marked task, and the instruction runs.
 *
 * The registers of a marked task are saved at each switch away from it and
 * loaded at each switch to it. The kernel does not keep the registers in the
 * array while another task runs, as rach2 does, since that would need a trap
 * on every first use after a switch. A child of `fork` gets the mark and the
 * registers of its parent; a program that `exec` starts gets neither.
 *
 * A signal handler is code of the same program that may use the array too,
 * so the frame of a signal holds the mark and the registers, as the frame of
 * x86 holds its FPU, and `rt_sigreturn` puts them back. The handler runs with
 * the array it found and the program goes on with the one it had.
 */

#include <linux/preempt.h>
#include <linux/sched.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <asm/array.h>
#include <asm/machine.h>

/* The opcodes of the instructions on the array, from `mov wN rX` to `xsh`. */
#define OPC_MFA	0x60
#define OPC_XSH	0x65

/* Saves the six registers of the array, in the order of thread.array. */
static void array_save(unsigned long *regs)
{
	unsigned long value;

	asm volatile("mov w0 %0" : "=r" (value));
	regs[0] = value;
	asm volatile("mov w1 %0" : "=r" (value));
	regs[1] = value;
	asm volatile("mov w2 %0" : "=r" (value));
	regs[2] = value;
	asm volatile("mov x0 %0" : "=r" (value));
	regs[3] = value;
	asm volatile("mov x1 %0" : "=r" (value));
	regs[4] = value;
	asm volatile("mov x2 %0" : "=r" (value));
	regs[5] = value;
}

/* Loads the six registers of the array from what array_save() kept. */
static void array_load(const unsigned long *regs)
{
	asm volatile("mov %0 w0" : : "r" (regs[0]));
	asm volatile("mov %0 w1" : : "r" (regs[1]));
	asm volatile("mov %0 w2" : : "r" (regs[2]));
	asm volatile("mov %0 x0" : : "r" (regs[3]));
	asm volatile("mov %0 x1" : : "r" (regs[4]));
	asm volatile("mov %0 x2" : : "r" (regs[5]));
}

/*
 * Gives the array to a program on its first instruction on the array, which
 * raised the privileged instruction exception. The caller has entered as for
 * any exception of a program, with interrupts on, so the read of the
 * instruction may fault in its page. Returns false for any other privileged
 * instruction, and for one on the array from a task that is already marked,
 * which runs with A set and raises it only if the kernel is wrong; the caller
 * then sends SIGILL.
 */
bool array_trap(struct pt_regs *regs)
{
	struct thread_struct *thread = &current->thread;
	u32 inst;
	u8 opcode;

	if (thread->array_used)
		return false;
	if (get_user(inst, (u32 __user *)regs->ip))
		return false;
	opcode = inst & 0xff;
	if (opcode < OPC_MFA || opcode > OPC_XSH)
		return false;

	/* A switch between the mark and the load would save another's array. */
	memset(thread->array, 0, sizeof(thread->array));
	preempt_disable();
	array_load(thread->array);
	thread->array_used = 1;
	preempt_enable();
	return true;
}

/* Called with interrupts off from switch_to() before the stacks change. */
void array_switch(struct task_struct *prev, struct task_struct *next)
{
	if (prev->thread.array_used)
		array_save(prev->thread.array);
	if (next->thread.array_used)
		array_load(next->thread.array);
}

/*
 * Gives a child of `fork` the registers its parent has now. The child's
 * thread_struct is a copy of the parent's, mark included, but the copy holds
 * the registers of the last switch away from the parent, not the live ones.
 */
void array_fork(struct task_struct *p)
{
	if (!p->thread.array_used)
		return;
	preempt_disable();
	array_save(p->thread.array);
	preempt_enable();
}

/* A program that `exec` starts has not used the array. */
void array_exec(void)
{
	current->thread.array_used = 0;
	memset(current->thread.array, 0, sizeof(current->thread.array));
}

/* Writes the mark and the registers of the array into the frame of a signal. */
int array_signal_save(struct array_context __user *ac)
{
	struct thread_struct *thread = &current->thread;
	unsigned long used = thread->array_used;

	/* The registers in thread.array are the live ones only after a save. */
	preempt_disable();
	if (used)
		array_save(thread->array);
	preempt_enable();

	if (__put_user(used, &ac->used))
		return -EFAULT;
	return __copy_to_user(ac->regs, thread->array, sizeof(ac->regs)) ?
	       -EFAULT : 0;
}

/*
 * Puts back the array that the frame of a signal holds. A task that was not
 * marked before the handler is not marked after it, and its registers are
 * zero again, as a program that has not used the array expects.
 */
int array_signal_restore(const struct array_context __user *ac)
{
	struct thread_struct *thread = &current->thread;
	unsigned long regs[6];
	unsigned long used;

	if (__get_user(used, &ac->used))
		return -EFAULT;
	if (__copy_from_user(regs, ac->regs, sizeof(regs)))
		return -EFAULT;
	if (!used)
		memset(regs, 0, sizeof(regs));

	preempt_disable();
	memcpy(thread->array, regs, sizeof(regs));
	thread->array_used = used != 0;
	array_load(thread->array);
	preempt_enable();
	return 0;
}
