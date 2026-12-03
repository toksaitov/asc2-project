// SPDX-License-Identifier: GPL-2.0
/*
 * Signals: the frame on the stack of a program that runs a handler, the way
 * back from the handler, and the system call that a signal has interrupted.
 */

#include <linux/entry-common.h>
#include <linux/linkage.h>
#include <linux/ptrace.h>
#include <linux/resume_user_mode.h>
#include <linux/sched.h>
#include <linux/signal.h>
#include <linux/syscalls.h>
#include <linux/uaccess.h>
#include <asm/array.h>
#include <asm/machine.h>
#include <asm/processor.h>
#include <asm/ptrace.h>
#include <asm/syscall.h>
#include <asm/syscalls.h>
#include <asm/ucontext.h>
#include <asm/unistd.h>

/* `li NR r7` and `int NR`, as the assembler encodes them. */
#define INSN_LI_R7(imm)	(((u32)(imm) << 16) | (7 << 8) | 0x90)
#define INSN_INT(imm)	(((u32)(imm) << 16) | 0x85)

/*
 * The frame of a signal. A handler is a C function, handler(sig, info, uc),
 * and C takes its arguments from the stack, so the frame starts with them,
 * as if a caller had pushed them. `lr` holds the address of `retcode`, two
 * instructions that make the system call `rt_sigreturn`, so the handler
 * returns into them with the stack pointer at the frame again. The array of
 * the dot-product unit follows the ucontext, as the FPU of x86 does, so the
 * ucontext of the C library stays as it is.
 */
struct rt_sigframe {
	unsigned long		sig;
	struct siginfo __user	*pinfo;
	struct ucontext __user	*puc;
	struct siginfo		info;
	struct ucontext		uc;
	struct array_context	array;
	u32			retcode[2];
};

/*
 * The registers of a program are the first fields of its trap frame. Of the
 * flags a program owns the four of arithmetic; the rest stay as they are.
 */
static int restore_sigcontext(struct pt_regs *regs,
			      struct sigcontext __user *sc)
{
	struct user_regs_struct saved;

	if (__copy_from_user(&saved, &sc->regs, sizeof(saved)))
		return -EFAULT;

	saved.flags = (saved.flags & CPU_FLAGS_ARITH) |
		      (regs->flags & ~(unsigned long)CPU_FLAGS_ARITH);
	memcpy(regs, &saved, sizeof(saved));
	return 0;
}

static int setup_sigcontext(struct sigcontext __user *sc,
			    struct pt_regs *regs)
{
	return __copy_to_user(&sc->regs, regs, sizeof(sc->regs)) ? -EFAULT : 0;
}

SYSCALL_DEFINE0(rt_sigreturn)
{
	struct pt_regs *regs = current_pt_regs();
	struct rt_sigframe __user *frame;
	sigset_t set;

	/* Always make any pending restarted system calls return -EINTR */
	current->restart_block.fn = do_no_restart_syscall;

	frame = (struct rt_sigframe __user *)regs->sp;
	if (!access_ok(frame, sizeof(*frame)))
		goto badframe;
	if (__copy_from_user(&set, &frame->uc.uc_sigmask, sizeof(set)))
		goto badframe;

	set_current_blocked(&set);

	if (restore_sigcontext(regs, &frame->uc.uc_mcontext))
		goto badframe;
	if (restore_altstack(&frame->uc.uc_stack))
		goto badframe;
	if (array_signal_restore(&frame->array))
		goto badframe;

	forget_syscall(regs);

	/* The result of this call is the `r0` that the frame has put back. */
	return regs->r0;

badframe:
	force_sig(SIGSEGV);
	return 0;
}

static int setup_rt_frame(struct ksignal *ksig, sigset_t *set,
			  struct pt_regs *regs)
{
	struct rt_sigframe __user *frame;
	unsigned long sp;
	int err = 0;

	sp = sigsp(regs->sp, ksig) - sizeof(*frame);
	frame = (struct rt_sigframe __user *)(sp & ~7UL);
	if (!access_ok(frame, sizeof(*frame)))
		return -EFAULT;

	err |= __put_user(ksig->sig, &frame->sig);
	err |= __put_user(&frame->info, &frame->pinfo);
	err |= __put_user(&frame->uc, &frame->puc);
	err |= copy_siginfo_to_user(&frame->info, &ksig->info);

	err |= __put_user(0, &frame->uc.uc_flags);
	err |= __put_user(NULL, &frame->uc.uc_link);
	err |= __save_altstack(&frame->uc.uc_stack, regs->sp);
	err |= setup_sigcontext(&frame->uc.uc_mcontext, regs);
	err |= __copy_to_user(&frame->uc.uc_sigmask, set, sizeof(*set));
	err |= array_signal_save(&frame->array);

	err |= __put_user(INSN_LI_R7(__NR_rt_sigreturn), &frame->retcode[0]);
	err |= __put_user(INSN_INT(SYSCALL_INT), &frame->retcode[1]);
	if (err)
		return -EFAULT;

	regs->ip = (unsigned long)ksig->ka.sa.sa_handler;
	regs->sp = (unsigned long)frame;
	regs->lr = (unsigned long)frame->retcode;
	return 0;
}

static void handle_signal(struct ksignal *ksig, struct pt_regs *regs)
{
	sigset_t *oldset = sigmask_to_save();
	int ret;

	ret = setup_rt_frame(ksig, oldset, regs);

	signal_setup_done(ret, ksig, 0);
}

/*
 * Delivers the signal that waits, on the way back to user mode.
 *
 * A system call that a signal has interrupted returns one of the ERESTART
 * codes, which no program ever sees. The call is made again: `r0` gets its
 * first argument back, and `ip` steps back to the `int`. If a handler runs
 * first and the call may not be made again after it, the call returns EINTR
 * instead. A call that goes on as restart_syscall keeps its own number,
 * which `do_syscall` puts back in `r7`, since a program expects `r7` to
 * survive the call. The mark of the pending restart tells that call from a
 * restart_syscall that the program makes itself, whose `r7` stays.
 */
void arch_do_signal_or_restart(struct pt_regs *regs)
{
	unsigned long continue_ip = 0, restart_ip = 0;
	bool syscall = in_syscall(regs);
	struct ksignal ksig;
	long retval = 0;

	if (syscall) {
		continue_ip = regs->ip;
		restart_ip = continue_ip - CPU_INST_SIZE;
		retval = regs->r0;

		forget_syscall(regs);

		switch (retval) {
		case -ERESTARTNOHAND:
		case -ERESTARTSYS:
		case -ERESTARTNOINTR:
		case -ERESTART_RESTARTBLOCK:
			regs->r0 = regs->orig_r0;
			regs->ip = restart_ip;
			break;
		}
	}

	if (get_signal(&ksig)) {
		if (regs->ip == restart_ip &&
		    (retval == -ERESTARTNOHAND ||
		     retval == -ERESTART_RESTARTBLOCK ||
		     (retval == -ERESTARTSYS &&
		      !(ksig.ka.sa.sa_flags & SA_RESTART)))) {
			regs->r0 = -EINTR;
			regs->ip = continue_ip;
		}

		handle_signal(&ksig, regs);
		return;
	}

	/* A call that must go on in another form does so as restart_syscall. */
	if (syscall && regs->ip == restart_ip &&
	    retval == -ERESTART_RESTARTBLOCK) {
		current->thread.restart_r7 = regs->r7;
		current->thread.restart_pending = 1;
		regs->r7 = __NR_restart_syscall;
	}

	restore_saved_sigmask();
}
