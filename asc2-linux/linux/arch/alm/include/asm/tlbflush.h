/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The TLB: the eight translations that the chip remembers, so that it does
 * not read the tables on every access.
 *
 * The chip puts a translation there when a lookup in the tables succeeds,
 * and never one of an entry without PTE_P. So a new page needs no flush. A
 * change of an entry that the chip may have seen does: the TLB would go on
 * with the old page or the old permission.
 *
 * The chip has no way to drop one translation. A write to `cr3` drops them
 * all, and with eight of them that is what every flush here does. A write
 * to `cr7` can replace one translation in place, which is left for the day
 * when a measurement asks for it.
 */
#ifndef _ASM_ALM_TLBFLUSH_H
#define _ASM_ALM_TLBFLUSH_H

#include <linux/mm_types.h>
#include <linux/sched.h>

static inline unsigned long read_cr3(void)
{
	unsigned long value;

	asm volatile("mov cr3 %0" : "=r" (value));
	return value;
}

/* Names the top table that the chip reads, and empties the TLB. */
static inline void write_cr3(unsigned long value)
{
	asm volatile("mov %0 cr3" : : "r" (value) : "memory");
}

static inline void local_flush_tlb_all(void)
{
	write_cr3(read_cr3());
}

/* The TLB holds translations of one address space: the one that runs. */
static inline void flush_tlb_mm(struct mm_struct *mm)
{
	if (mm == current->active_mm)
		local_flush_tlb_all();
}

static inline void flush_tlb_page(struct vm_area_struct *vma,
				  unsigned long addr)
{
	flush_tlb_mm(vma->vm_mm);
}

static inline void flush_tlb_range(struct vm_area_struct *vma,
				   unsigned long start, unsigned long end)
{
	flush_tlb_mm(vma->vm_mm);
}

/* The addresses of vmalloc() are in every address space. */
static inline void flush_tlb_kernel_range(unsigned long start,
					  unsigned long end)
{
	local_flush_tlb_all();
}

#define flush_tlb_all()	local_flush_tlb_all()

#endif /* _ASM_ALM_TLBFLUSH_H */
