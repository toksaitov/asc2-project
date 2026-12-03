/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Page tables.
 *
 * With paging on, the chip translates every address below KERN_BASE through
 * two levels of tables, as asc.h of the emulator describes. The top table,
 * whose physical address is in `cr3`, has 1024 entries, one for each 4 MB,
 * and an entry names a second table of 1024 entries, one for each page of
 * 4 KB. The chip reads the page number of an entry, bits 31:12, and three
 * bits more, and it never writes an entry:
 *
 *     PTE_P  the entry is in use; without it the chip reads no other bit
 *     PTE_W  the page may be written, by the kernel too, as on x86 with WP
 *     PTE_U  the page may be used in user mode
 *
 * Bits 11:3 are free for the kernel, which has to know more of a page than
 * the chip tells. Here they are:
 *
 *     _PAGE_PRESENT   the page is in RAM
 *     _PAGE_READ      the program may read the page, and run it: the machine
 *                     has no bit that forbids execution
 *     _PAGE_WRITE     the program may write the page
 *     _PAGE_ACCESSED  the page was used since the kernel last asked (young)
 *     _PAGE_DIRTY     the page was written since it was last clean
 *
 * An x86 sets its accessed and dirty bits by itself. This chip sets none, so
 * the kernel learns of the first use and of the first write by a fault, as
 * on MIPS. The chip's bits follow from the kernel's by one rule, which
 * pte_sync() applies to every entry that the functions below make:
 *
 *     PTE_P = _PAGE_PRESENT and _PAGE_READ and _PAGE_ACCESSED
 *     PTE_W = PTE_P and _PAGE_WRITE and _PAGE_DIRTY
 *
 * So the chip does not see a page that is old, and refuses a write to a page
 * that is clean. The fault ends in handle_mm_fault(), which makes the entry
 * young or dirty with pte_mkyoung() and pte_mkdirty(), and the access is
 * made again. A page of PROT_NONE is present and not readable, and the chip
 * never sees it. A page that is copied when it is written lacks _PAGE_WRITE
 * and not _PAGE_DIRTY, which tells it from a clean page.
 *
 * An entry that is not zero and has no _PAGE_PRESENT names a page in swap:
 *
 *     bit 0      0, where PTE_P is
 *     bit 1      set if one program alone has the page
 *     bit 3      0, where _PAGE_PRESENT is
 *     bits 8:4   the swap device
 *     bits 31:9  the place of the page on the device
 *
 * The kernel has no other form of an absent entry: a page of a file that is
 * not in RAM has an entry of zero.
 *
 * Without the MMU the kernel has no tables, and the end of this file is what
 * the common code asks for all the same.
 */
#ifndef _ASM_ALM_PGTABLE_H
#define _ASM_ALM_PGTABLE_H

#include <asm-generic/pgtable-nopmd.h>
#include <asm/machine.h>
#include <asm/page.h>
#include <asm/processor.h>

#ifdef CONFIG_MMU

/* The Two Levels */

#define PGDIR_SHIFT	22
#define PGDIR_SIZE	(_AC(1, UL) << PGDIR_SHIFT)
#define PGDIR_MASK	(~(PGDIR_SIZE - 1))

#define PTRS_PER_PGD	1024
#define PTRS_PER_PTE	1024

/* The entries of a top table that belong to the program. */
#define USER_PTRS_PER_PGD	(TASK_SIZE / PGDIR_SIZE)

/*
 * The addresses from TASK_SIZE up to KERN_BASE are translated and are the
 * kernel's: no entry there has PTE_U. vmalloc() has the first 16 MB of them,
 * twice the RAM of the machine. paging_init() makes the second tables of
 * these addresses once, and every top table names them, so a mapping that
 * the kernel makes there shows in every address space at once.
 */
#define VMALLOC_START	TASK_SIZE
#define VMALLOC_END	(VMALLOC_START + _AC(0x01000000, UL))

/* Entry Bits */

#define _PAGE_PRESENT	0x008
#define _PAGE_READ	0x010
#define _PAGE_WRITE	0x020
#define _PAGE_ACCESSED	0x040
#define _PAGE_DIRTY	0x080

/* Set in an entry of swap if one program alone has the page. */
#define _PAGE_SWP_EXCLUSIVE	0x002

/*
 * An entry of the top table allows everything, as in rach2: the entry of
 * the second table decides.
 */
#define _PAGE_TABLE	(PTE_P | PTE_W | PTE_U)

/* What a change of the protection of a page keeps of its entry. */
#define _PAGE_CHG_MASK	(PAGE_MASK | _PAGE_ACCESSED | _PAGE_DIRTY)

/*
 * The protections. A new page is young, since it is made for the access
 * that has just faulted. It becomes dirty on its first write.
 */
#define _PAGE_BASE	(_PAGE_PRESENT | _PAGE_ACCESSED | PTE_U)

#define PAGE_NONE	__pgprot(_PAGE_BASE)
#define PAGE_READONLY	__pgprot(_PAGE_BASE | _PAGE_READ)
#define PAGE_COPY	PAGE_READONLY
#define PAGE_SHARED	__pgprot(_PAGE_BASE | _PAGE_READ | _PAGE_WRITE)
#define PAGE_KERNEL	__pgprot(_PAGE_PRESENT | _PAGE_READ | _PAGE_WRITE | \
				 _PAGE_ACCESSED | _PAGE_DIRTY)

#ifndef __ASSEMBLER__

struct mm_struct;
struct vm_area_struct;
struct vm_fault;

/* In mm/init.c. The top table of the kernel itself. */
extern pgd_t swapper_pg_dir[PTRS_PER_PGD];
void paging_init(void);

#define pgd_ERROR(e) \
	pr_err("%s:%d: bad pgd %08lx.\n", __FILE__, __LINE__, pgd_val(e))
#define pte_ERROR(e) \
	pr_err("%s:%d: bad pte %08lx.\n", __FILE__, __LINE__, pte_val(e))

/*
 * Entries of the Top Table
 *
 * The common code walks four levels and more. Two of ours are real, and
 * asm-generic/pgtable-nopmd.h folds the rest, so what the common code calls
 * a `pmd` is an entry of the top table.
 */

static inline void set_pmd(pmd_t *pmdp, pmd_t pmd)
{
	*pmdp = pmd;
}

static inline void pmd_clear(pmd_t *pmdp)
{
	set_pmd(pmdp, __pmd(0));
}

static inline int pmd_none(pmd_t pmd)
{
	return pmd_val(pmd) == 0;
}

static inline int pmd_present(pmd_t pmd)
{
	return (pmd_val(pmd) & PTE_P) != 0;
}

static inline int pmd_bad(pmd_t pmd)
{
	return (pmd_val(pmd) & ~PAGE_MASK) != _PAGE_TABLE;
}

#define pmd_pfn(pmd)	(pmd_val(pmd) >> PAGE_SHIFT)
#define pmd_page(pmd)	pfn_to_page(pmd_pfn(pmd))

/* The second table that the entry names, at its address in the kernel. */
static inline unsigned long pmd_page_vaddr(pmd_t pmd)
{
	return (unsigned long)__va(pmd_val(pmd) & PAGE_MASK);
}

/* Entries of a Second Table */

/* Gives the entry the bits of the chip that its other bits call for. */
static inline pte_t pte_sync(pte_t pte)
{
	const unsigned long seen = _PAGE_PRESENT | _PAGE_READ | _PAGE_ACCESSED;
	const unsigned long written = _PAGE_WRITE | _PAGE_DIRTY;
	unsigned long val = pte_val(pte) & ~(unsigned long)(PTE_P | PTE_W);

	if ((val & seen) == seen) {
		val |= PTE_P;
		if ((val & written) == written)
			val |= PTE_W;
	}
	return __pte(val);
}

#define PFN_PTE_SHIFT	PAGE_SHIFT

static inline unsigned long pte_pfn(pte_t pte)
{
	return pte_val(pte) >> PAGE_SHIFT;
}

static inline pte_t pfn_pte(unsigned long pfn, pgprot_t prot)
{
	return pte_sync(__pte((pfn << PAGE_SHIFT) | pgprot_val(prot)));
}

#define pte_page(pte)	pfn_to_page(pte_pfn(pte))

static inline void set_pte(pte_t *ptep, pte_t pte)
{
	*ptep = pte;
}

static inline void pte_clear(struct mm_struct *mm, unsigned long addr,
			     pte_t *ptep)
{
	set_pte(ptep, __pte(0));
}

static inline int pte_none(pte_t pte)
{
	return pte_val(pte) == 0;
}

static inline int pte_present(pte_t pte)
{
	return (pte_val(pte) & _PAGE_PRESENT) != 0;
}

/* The next four are for an entry that is present. */

static inline int pte_write(pte_t pte)
{
	return (pte_val(pte) & _PAGE_WRITE) != 0;
}

static inline int pte_dirty(pte_t pte)
{
	return (pte_val(pte) & _PAGE_DIRTY) != 0;
}

static inline int pte_young(pte_t pte)
{
	return (pte_val(pte) & _PAGE_ACCESSED) != 0;
}

static inline pte_t pte_wrprotect(pte_t pte)
{
	return pte_sync(__pte(pte_val(pte) & ~(unsigned long)_PAGE_WRITE));
}

static inline pte_t pte_mkwrite_novma(pte_t pte)
{
	return pte_sync(__pte(pte_val(pte) | _PAGE_WRITE));
}

static inline pte_t pte_mkclean(pte_t pte)
{
	return pte_sync(__pte(pte_val(pte) & ~(unsigned long)_PAGE_DIRTY));
}

static inline pte_t pte_mkdirty(pte_t pte)
{
	return pte_sync(__pte(pte_val(pte) | _PAGE_DIRTY));
}

static inline pte_t pte_mkold(pte_t pte)
{
	return pte_sync(__pte(pte_val(pte) & ~(unsigned long)_PAGE_ACCESSED));
}

static inline pte_t pte_mkyoung(pte_t pte)
{
	return pte_sync(__pte(pte_val(pte) | _PAGE_ACCESSED));
}

/*
 * The common code makes the entry of a page that has just faulted with this
 * function. The page is young then, and saying so spares the second fault
 * that would find it out.
 */
#define pte_sw_mkyoung	pte_mkyoung

static inline pte_t pte_modify(pte_t pte, pgprot_t newprot)
{
	return pte_sync(__pte((pte_val(pte) & _PAGE_CHG_MASK) |
			      (pgprot_val(newprot) & ~_PAGE_CHG_MASK)));
}

/*
 * The chip looks an address up in the tables by itself when its TLB does
 * not have it, so a new entry needs no word to the chip.
 */
static inline void update_mmu_cache_range(struct vm_fault *vmf,
					  struct vm_area_struct *vma,
					  unsigned long addr, pte_t *ptep,
					  unsigned int nr)
{
}

#define update_mmu_cache(vma, addr, ptep) \
	update_mmu_cache_range(NULL, vma, addr, ptep, 1)

/* Entries of Swap */

#define __swp_type(x)		(((x).val >> 4) & 0x1f)
#define __swp_offset(x)		((x).val >> 9)
#define __swp_entry(type, offset) \
	((swp_entry_t) { (((type) & 0x1f) << 4) | ((offset) << 9) })

#define __pte_to_swp_entry(pte)	((swp_entry_t) { pte_val(pte) })
#define __swp_entry_to_pte(x)	((pte_t) { (x).val })

#define MAX_SWAPFILES_CHECK()	BUILD_BUG_ON(MAX_SWAPFILES_SHIFT > 5)

static inline bool pte_swp_exclusive(pte_t pte)
{
	return (pte_val(pte) & _PAGE_SWP_EXCLUSIVE) != 0;
}

static inline pte_t pte_swp_mkexclusive(pte_t pte)
{
	return __pte(pte_val(pte) | _PAGE_SWP_EXCLUSIVE);
}

static inline pte_t pte_swp_clear_exclusive(pte_t pte)
{
	return __pte(pte_val(pte) & ~(unsigned long)_PAGE_SWP_EXCLUSIVE);
}

#endif /* __ASSEMBLER__ */

#else /* CONFIG_MMU */

#define pgd_present(pgd)	(1)
#define pgd_none(pgd)		(0)
#define pgd_bad(pgd)		(0)
#define pgd_clear(pgdp)

#define PAGE_NONE	__pgprot(0)
#define PAGE_SHARED	__pgprot(0)
#define PAGE_COPY	__pgprot(0)
#define PAGE_READONLY	__pgprot(0)
#define PAGE_KERNEL	__pgprot(0)

#define swapper_pg_dir	((pgd_t *) NULL)

/* With no translation every address is as good as any other for vmalloc. */
#define VMALLOC_START	_AC(0, UL)
#define VMALLOC_END	_AC(0xffffffff, UL)
#define KMAP_START	_AC(0, UL)
#define KMAP_END	_AC(0xffffffff, UL)

#endif /* CONFIG_MMU */

#ifndef __ASSEMBLER__

/* A page of zeros for whoever needs to read zeros. */
extern unsigned long empty_zero_page[PAGE_SIZE / sizeof(unsigned long)];
#define ZERO_PAGE(vaddr)	virt_to_page(empty_zero_page)

#endif /* __ASSEMBLER__ */

#endif /* _ASM_ALM_PGTABLE_H */
