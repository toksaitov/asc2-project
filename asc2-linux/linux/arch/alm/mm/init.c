// SPDX-License-Identifier: GPL-2.0
/*
 * The tables of the kernel itself.
 *
 * The kernel runs in its window, from KERN_BASE on, which the chip maps to
 * the physical addresses with no table. So the kernel needs no entry for
 * its code, its data or the RAM that it gives out, and its top table starts
 * empty: head.S turns paging on with this table before any C code runs,
 * and every address below KERN_BASE then faults until somebody maps it.
 *
 * The tables that the kernel does need are the second tables of the
 * addresses of vmalloc(), which paging_init() makes.
 */

#include <linux/init.h>
#include <linux/linkage.h>
#include <linux/memblock.h>
#include <linux/mm.h>
#include <linux/pgtable.h>
#include <asm/pgalloc.h>
#include <asm/pgtable.h>

/*
 * The top table of the kernel, and of every thread of the kernel that runs
 * before the first program. It has its zeros in the image of the kernel:
 * head.S names it in `cr3` before it clears the variables without a value.
 */
pgd_t swapper_pg_dir[PTRS_PER_PGD] __page_aligned_data;

/*
 * Makes a second table for each 4 MB from VMALLOC_START to VMALLOC_END and
 * puts it into the kernel's top table. The top table of a program gets the
 * same entries from pgd_alloc(), and no table is added later, so what the
 * kernel maps there is mapped for every program without a fault.
 */
void __init paging_init(void)
{
	unsigned long addr;

	for (addr = VMALLOC_START; addr < VMALLOC_END; addr += PGDIR_SIZE) {
		pte_t *table = memblock_alloc_or_panic(PAGE_SIZE, PAGE_SIZE);

		pmd_populate_kernel(&init_mm, pmd_off_k(addr), table);
	}
}
