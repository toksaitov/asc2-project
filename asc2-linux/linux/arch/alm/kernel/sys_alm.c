// SPDX-License-Identifier: GPL-2.0
/*
 * The system calls that only Alm has. The machine has no register for the
 * thread pointer of a program and no instruction that compares and swaps a
 * word of memory in one step, so the kernel keeps the one and does the
 * other, as it does on m68k.
 */

#include <linux/align.h>
#include <linux/irqflags.h>
#include <linux/memblock.h>
#include <linux/mm.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/syscalls.h>
#include <linux/thread_info.h>
#include <linux/uaccess.h>
#include <asm/syscall.h>

/*
 * The thread pointer is the address that the C library of a program has
 * given the thread that runs: the place of its own variables. `clone` with
 * CLONE_SETTLS sets it for a new thread, in `copy_thread`.
 */
SYSCALL_DEFINE1(set_thread_area, unsigned long, tp)
{
	current_thread_info()->tp_value = tp;
	return 0;
}

SYSCALL_DEFINE0(get_thread_area)
{
	return current_thread_info()->tp_value;
}

/*
 * Has the kernel bring the page of the word in and make it writable, as a
 * write of the program would, with nothing written.
 */
static int fault_in_word(u32 __user *mem)
{
	struct mm_struct *mm = current->mm;
	int err;

	mmap_read_lock(mm);
	err = fixup_user_fault(mm, (unsigned long)mem, FAULT_FLAG_WRITE, NULL);
	mmap_read_unlock(mm);
	return err;
}

/*
 * If the word at `mem` holds `old`, stores `new` there. The result is the
 * value that the word held, so the store was made if the result is `old`.
 *
 * The machine has one CPU, and nothing else runs on it while interrupts are
 * off, so the comparison and the store are one step for every other thread.
 * Neither may wait for a page in between. With page faults disabled, an
 * access that would wait fails instead; the kernel then brings the page in
 * with interrupts on and starts again.
 *
 * Every value of a word is a result, so no result can stand for an error:
 * for a word that the program may not write, the program gets the signal
 * that its own write would have got, and the result means nothing. A word
 * that does not hold `old` is written back as it is, so that the program
 * gets the signal whether the comparison holds or not, as `lock cmpxchg`
 * does on x86. A result that looks like an ERESTART code is still a word,
 * so the call is never made again.
 *
 * Without the MMU the kernel reaches the word at its own address, and a
 * store outside RAM, to the boot ROM for one, would fault in the kernel. A
 * word outside RAM is therefore one that the program may not write.
 */
SYSCALL_DEFINE3(atomic_cmpxchg_32, u32 __user *, mem, u32, old, u32, new)
{
	unsigned long flags;
	u32 value;
	int err;

	forget_syscall(current_pt_regs());

	if (!IS_ALIGNED((unsigned long)mem, sizeof(*mem)) ||
	    !access_ok(mem, sizeof(*mem)))
		goto bad;
#ifndef CONFIG_MMU
	if (PFN_DOWN(__pa(mem)) >= max_low_pfn)
		goto bad;
#endif

	for (;;) {
		local_irq_save(flags);
		pagefault_disable();
		err = __get_user(value, mem);
		if (!err)
			err = __put_user(value == old ? new : value, mem);
		pagefault_enable();
		local_irq_restore(flags);

		if (!err)
			return value;
		if (fault_in_word(mem))
			goto bad;
	}

bad:
	force_sig_fault(SIGSEGV, SEGV_ACCERR, mem);
	return -EFAULT;
}
