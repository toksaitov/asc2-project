/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Pages and the addresses of the kernel.
 *
 * The kernel sees RAM from PAGE_OFFSET on. Without the MMU that is the
 * physical address 0, so an address of the kernel is a physical address.
 * With the MMU it is KERN_BASE, the start of the kernel's window: the chip
 * takes KERN_BASE off an address there in kernel mode and asks no table, and
 * refuses the address in user mode. The lower half of the addresses is then
 * free for the tables of the programs.
 */
#ifndef _ASM_ALM_PAGE_H
#define _ASM_ALM_PAGE_H

#include <linux/const.h>
#include <vdso/page.h>

#define PAGE_OFFSET	_AC(CONFIG_PAGE_OFFSET, UL)

/*
 * The loader puts the kernel this far above the start of RAM, at RP_DMA_SIZE
 * of machine.h, above the RAM that the disk reaches. The page of the
 * interrupt vector table and the page that setup.c keeps for the disk lie
 * below it.
 */
#define KERNEL_LOAD_OFFSET	_AC(0x00030000, UL)

#ifndef __ASSEMBLER__

#define clear_page(page)	memset((page), 0, PAGE_SIZE)
#define copy_page(to, from)	memcpy((to), (from), PAGE_SIZE)

#define clear_user_page(page, vaddr, pg)	clear_page(page)
#define copy_user_page(to, from, vaddr, pg)	copy_page(to, from)

typedef struct { unsigned long pte; } pte_t;
typedef struct { unsigned long pgd; } pgd_t;
typedef struct { unsigned long pgprot; } pgprot_t;
typedef struct page *pgtable_t;

#define pte_val(x)	((x).pte)
#define pgd_val(x)	((x).pgd)
#define pgprot_val(x)	((x).pgprot)

#define __pte(x)	((pte_t) { (x) })
#define __pgd(x)	((pgd_t) { (x) })
#define __pgprot(x)	((pgprot_t) { (x) })

#define __va(x)		((void *)((unsigned long)(x) + PAGE_OFFSET))
#define __pa(x)		((unsigned long)(x) - PAGE_OFFSET)

#define virt_to_pfn(kaddr)	(__pa(kaddr) >> PAGE_SHIFT)
#define pfn_to_virt(pfn)	__va((pfn) << PAGE_SHIFT)

#define virt_to_page(kaddr)	pfn_to_page(virt_to_pfn(kaddr))
#define page_to_virt(page)	pfn_to_virt(page_to_pfn(page))

#define virt_addr_valid(kaddr)	pfn_valid(virt_to_pfn(kaddr))

#endif /* __ASSEMBLER__ */

#include <asm-generic/memory_model.h>
#include <asm-generic/getorder.h>

#endif /* _ASM_ALM_PAGE_H */
