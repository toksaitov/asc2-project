// SPDX-License-Identifier: GPL-2.0
/*
 * Page faults.
 *
 * The chip raises one when it may not use an address below KERN_BASE: the
 * address has no entry with PTE_P in the tables, or the entry lacks PTE_W
 * for a write or PTE_U for user mode. The address is in `cr2` and the cause
 * in `cr5`, and entry.S has put both into the trap frame. The instruction
 * has changed nothing and runs again when the handler returns.
 *
 * Most faults are no errors. A program gets a page of its stack, its heap
 * or its file on the first use; a page that fork() has left to parent and
 * child is copied on the first write; and since the chip keeps no accessed
 * and no dirty bit, the first use of an old page and the first write to a
 * clean one fault too, as asm/pgtable.h tells. handle_mm_fault() of the
 * common code does all of that. This file finds out whether the address is
 * one that the program may use so, and what to do when it is not.
 *
 * The kernel faults in the same way when it reads or writes the memory of a
 * program for a system call, and its write to a clean page is refused as a
 * write of the program is. Such a fault is repaired like the program's own.
 * If it cannot be, the kernel goes on at the address that the exception
 * table gives for the instruction, and the system call fails with EFAULT.
 */

#include <linux/entry-common.h>
#include <linux/extable.h>
#include <linux/kernel.h>
#include <linux/mm.h>
#include <linux/perf_event.h>
#include <linux/ptrace.h>
#include <linux/sched/signal.h>
#include <linux/uaccess.h>
#include <asm/machine.h>
#include <asm/pgtable.h>
#include <asm/processor.h>
#include <asm/ptrace.h>
#include <asm/tlbflush.h>
#include <asm/traps.h>

/*
 * A fault of the kernel that nothing can repair. An instruction that reads
 * or writes for a program goes on at its other address. Any other is an
 * error of the kernel, which stops the task.
 */
static void kernel_fault(struct pt_regs *regs, unsigned long addr)
{
	if (fixup_exception(regs))
		return;

	pr_alert("Unable to handle kernel %s at virtual address %08lx\n",
		 addr < PAGE_SIZE ? "NULL pointer dereference" :
				    "paging request", addr);
	die(regs, "Oops");
}

/* An address that may not be used so: a signal for a program. */
static void bad_area(struct pt_regs *regs, unsigned long addr, int signo,
		     int code)
{
	if (user_mode(regs))
		force_sig_fault(signo, code, (void __user *)addr);
	else
		kernel_fault(regs, addr);
}

/*
 * Where the chip found the fault: 0 in its TLB, 1 in the top table and 2 in
 * a second table.
 */
static unsigned int fault_level(unsigned long cause)
{
	return (cause >> CPU_CAUSE_LVL_SHIFT) & 0x3;
}

/* Tells whether the area forbids the access that has faulted. */
static bool access_error(unsigned long cause, struct vm_area_struct *vma)
{
	if (cause & CPU_CAUSE_W)
		return !(vma->vm_flags & VM_WRITE);

	/* The machine can run whatever it can read. */
	return !vma_is_accessible(vma);
}

static void handle_page_fault(struct pt_regs *regs)
{
	unsigned long addr = regs->addr;
	unsigned long cause = regs->cause;
	struct mm_struct *mm = current->mm;
	unsigned int flags = FAULT_FLAG_DEFAULT;
	struct vm_area_struct *vma;
	vm_fault_t fault;

	/*
	 * The chip could not read a table: an entry of a top table names a
	 * page outside RAM, or the bus has refused the read. The kernel has
	 * written something wrong into a table.
	 */
	if (cause & (CPU_CAUSE_M | CPU_CAUSE_STAT_MASK)) {
		pr_alert("Unreadable page table for the address %08lx\n", addr);
		die(regs, "Oops");
	}

	/*
	 * No program has a page from TASK_SIZE on. The kernel has the
	 * addresses of vmalloc() there, whose tables are in every address
	 * space, so a fault there is a use of an address that nobody has
	 * mapped. A program that names an address of the kernel's window
	 * comes here too, from a bus error.
	 */
	if (addr >= TASK_SIZE) {
		bad_area(regs, addr, SIGSEGV, SEGV_MAPERR);
		return;
	}

	/*
	 * The chip found the fault in its TLB (level 0) and not in a table:
	 * it remembers the page with less right than the access needs.
	 * Whatever the repair changes in the table, that translation must
	 * go, or the access would fault again for ever.
	 */
	if ((cause & CPU_CAUSE_P) && fault_level(cause) == 0)
		local_flush_tlb_all();

	if (!regs_irqs_disabled(regs))
		local_irq_enable();

	/*
	 * A thread of the kernel has no address space to look in, and code
	 * that has asked for no page faults must not wait for a page.
	 */
	if (faulthandler_disabled() || !mm) {
		bad_area(regs, addr, SIGSEGV, SEGV_MAPERR);
		return;
	}

	if (user_mode(regs))
		flags |= FAULT_FLAG_USER;
	if (cause & CPU_CAUSE_W)
		flags |= FAULT_FLAG_WRITE;
	if (cause & CPU_CAUSE_F)
		flags |= FAULT_FLAG_INSTRUCTION;

	perf_sw_event(PERF_COUNT_SW_PAGE_FAULTS, 1, regs, addr);

retry:
	/* The area of the address, with the stack grown down to it if need be. */
	vma = lock_mm_and_find_vma(mm, addr, regs);
	if (!vma) {
		bad_area(regs, addr, SIGSEGV, SEGV_MAPERR);
		return;
	}

	if (access_error(cause, vma)) {
		mmap_read_unlock(mm);
		bad_area(regs, addr, SIGSEGV, SEGV_ACCERR);
		return;
	}

	fault = handle_mm_fault(vma, addr, flags, regs);

	/* A signal that ends the wait for the page; the lock is released. */
	if (fault_signal_pending(fault, regs)) {
		if (!user_mode(regs))
			kernel_fault(regs, addr);
		return;
	}

	/* Done, lock and all. */
	if (fault & VM_FAULT_COMPLETED)
		return;

	/* The common code has released the lock to wait and wants to be asked again. */
	if (fault & VM_FAULT_RETRY) {
		flags |= FAULT_FLAG_TRIED;
		goto retry;
	}

	mmap_read_unlock(mm);

	if (!(fault & VM_FAULT_ERROR))
		return;

	if (fault & VM_FAULT_OOM) {
		if (user_mode(regs))
			pagefault_out_of_memory();
		else
			kernel_fault(regs, addr);
	} else if (fault & VM_FAULT_SIGSEGV) {
		bad_area(regs, addr, SIGSEGV, SEGV_MAPERR);
	} else {
		/* The page is past the end of its file, or cannot be read. */
		bad_area(regs, addr, SIGBUS, BUS_ADRERR);
	}
}

/*
 * A page fault, from `do_exception`. The fault may have happened in a
 * program or in the kernel, with interrupts on or off, and the common entry
 * code needs to hear of both ends of it.
 */
asmlinkage __visible void do_page_fault(struct pt_regs *regs)
{
	irqentry_state_t state = irqentry_enter(regs);

	handle_page_fault(regs);

	local_irq_disable();
	irqentry_exit(regs, state);
}
