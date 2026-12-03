/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Making and freeing page tables. A table of either level is one page, and
 * the common code makes and frees it. What is the port's own is the form of
 * an entry of the top table, and what a new top table holds.
 */
#ifndef _ASM_ALM_PGALLOC_H
#define _ASM_ALM_PGALLOC_H

#include <linux/mm.h>
#include <asm/pgtable.h>

#include <asm-generic/pgalloc.h>

#ifdef CONFIG_MMU

/* Puts a second table into an entry of the top table. */
static inline void pmd_populate_kernel(struct mm_struct *mm, pmd_t *pmd,
				       pte_t *pte)
{
	set_pmd(pmd, __pmd(__pa(pte) | _PAGE_TABLE));
}

static inline void pmd_populate(struct mm_struct *mm, pmd_t *pmd,
				pgtable_t pte)
{
	set_pmd(pmd, __pmd(page_to_phys(pte) | _PAGE_TABLE));
}

/* In mm/pgtable.c. A top table for a new address space. */
pgd_t *pgd_alloc(struct mm_struct *mm);

#define __pte_free_tlb(tlb, pte, addr) \
	tlb_remove_ptdesc((tlb), page_ptdesc(pte))

#endif /* CONFIG_MMU */

#endif /* _ASM_ALM_PGALLOC_H */
