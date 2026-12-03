/*
    The kernel's side of what the memory code of `linux/arch/alm/mm` uses,
    for the test of that code before a compiler for the kernel exists.

    The build of the test makes every header that the code names a line that
    includes this file, all but the headers of the port that TinyCC can read
    as they are: asm/machine.h, asm/page.h, asm/pgtable.h, asm/pgalloc.h,
    asm/processor.h, asm/ptrace.h, asm/traps.h and asm/mmu_context.h. A
    structure here has the fields of the kernel's that the code or a check
    uses, and the fields of the stand-in's own. The functions are in
    kernel.c, and the instructions that C cannot write in boot.s.
*/

#ifndef STANDIN_KERNEL_H
#define STANDIN_KERNEL_H

#include <stdbool.h>
#include <stddef.h>

/* Types and Small Things */

typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long phys_addr_t;
typedef unsigned long vm_flags_t;
typedef unsigned int vm_fault_t;

#define __AC(X, Y) (X##Y)
#define _AC(X, Y)  __AC(X, Y)

#define PAGE_SHIFT 12
#define PAGE_SIZE  (_AC(1, UL) << PAGE_SHIFT)
#define PAGE_MASK  (~(PAGE_SIZE - 1))

#define __init
#define __user
#define __force
#define __visible
#define asmlinkage
#define __noreturn __attribute__((noreturn))

/* The kernel puts such a variable into its image, where it has its value
   before the variables without one are cleared. */
#define __page_aligned_data __attribute__((section(".data"), aligned(4096)))

#define BUILD_BUG_ON(condition) ((void) 0)

void *memset(void *dst, int value, size_t size);
void *memcpy(void *dst, const void *src, size_t size);

void standin_printf(const char *fmt, ...);

#define pr_err(...)   standin_printf(__VA_ARGS__)
#define pr_alert(...) standin_printf(__VA_ARGS__)

/* Pages and Tables */

struct page;
struct mm_struct;
struct vm_area_struct;
struct pt_regs;

#include <asm/page.h>

/* What asm-generic/pgtable-nopmd.h makes of two levels: a `pmd` is an entry
   of the top table. */
typedef struct
{
    pgd_t pgd;
} pmd_t;

#define pmd_val(x) (pgd_val((x).pgd))
#define __pmd(x)   ((pmd_t) { __pgd(x) })

typedef struct
{
    unsigned long val;
} swp_entry_t;

unsigned long standin_page_to_phys(struct page *page);
struct page *standin_pfn_to_page(unsigned long pfn);

#define page_to_phys(page) standin_page_to_phys(page)
#define pfn_to_page(pfn)   standin_pfn_to_page(pfn)

#include <asm/pgtable.h>

#define pmd_off_k(addr) ((pmd_t *) &swapper_pg_dir[(addr) >> PGDIR_SHIFT])

/* A page of zeros from the pool of the test, by its address in the kernel */
void *standin_alloc_page(void);

#define memblock_alloc_or_panic(size, align) standin_alloc_page()
#define __pgd_alloc(mm, order)               ((pgd_t *) standin_alloc_page())

#define VM_NONE   0x0
#define VM_READ   0x1
#define VM_WRITE  0x2
#define VM_EXEC   0x4
#define VM_SHARED 0x8

pgprot_t vm_get_page_prot(vm_flags_t vm_flags);

#define DECLARE_VM_GET_PAGE_PROT \
    pgprot_t vm_get_page_prot(vm_flags_t vm_flags) \
    { \
        return protection_map[vm_flags & (VM_READ | VM_WRITE | VM_EXEC | VM_SHARED)]; \
    }

/* The TLB, as asm/tlbflush.h of the port has it, whose two instructions
   TinyCC cannot write */
unsigned long read_cr3(void);
void write_cr3(unsigned long value);
void local_flush_tlb_all(void);
void flush_tlb_mm(struct mm_struct *mm);
void flush_tlb_page(struct vm_area_struct *vma, unsigned long addr);

/* Address Spaces and Tasks */

/* A part of an address space: the addresses from `vm_start` up to `vm_end`
   and what a program may do there. */
struct vm_area_struct
{
    unsigned long vm_start;
    unsigned long vm_end;
    vm_flags_t vm_flags;
    struct mm_struct *vm_mm;

    /* Of the stand-in */
    void *backing;      // the pages of a file that the area shows, or NULL for memory of the program's own
    vm_fault_t failure; // what `handle_mm_fault` answers in place of its work, if not 0
};

#define STANDIN_AREAS 8

struct mm_struct
{
    pgd_t *pgd;

    /* Of the stand-in */
    struct vm_area_struct areas[STANDIN_AREAS];
    unsigned area_count;
    int lock_depth; // how many times the lock of the address space is held
};

extern struct mm_struct init_mm;

/* The fields that entry.S of the port reads come first, as the offsets of
   the test say. */
struct task_struct
{
    struct
    {
        unsigned long sp;
        int array_used; // 0: no task of the test uses the dot-product unit
    } thread;
    unsigned long *stack;
    struct mm_struct *mm;
    struct mm_struct *active_mm;
};

extern struct task_struct *current_task;

#define current current_task

#define vma_is_accessible(vma) (((vma)->vm_flags & (VM_READ | VM_WRITE | VM_EXEC)) != 0)

/* Faults */

#define FAULT_FLAG_WRITE         0x01
#define FAULT_FLAG_ALLOW_RETRY   0x04
#define FAULT_FLAG_KILLABLE      0x10
#define FAULT_FLAG_TRIED         0x20
#define FAULT_FLAG_USER          0x40
#define FAULT_FLAG_INSTRUCTION   0x100
#define FAULT_FLAG_INTERRUPTIBLE 0x200
#define FAULT_FLAG_DEFAULT       (FAULT_FLAG_ALLOW_RETRY | FAULT_FLAG_KILLABLE | FAULT_FLAG_INTERRUPTIBLE)

#define VM_FAULT_OOM       0x0001
#define VM_FAULT_SIGBUS    0x0002
#define VM_FAULT_SIGSEGV   0x0040
#define VM_FAULT_RETRY     0x0400
#define VM_FAULT_COMPLETED 0x4000
#define VM_FAULT_ERROR     (VM_FAULT_OOM | VM_FAULT_SIGBUS | VM_FAULT_SIGSEGV)

struct vm_area_struct *lock_mm_and_find_vma(struct mm_struct *mm, unsigned long addr, struct pt_regs *regs);
void mmap_read_unlock(struct mm_struct *mm);
vm_fault_t handle_mm_fault(struct vm_area_struct *vma, unsigned long addr, unsigned int flags, struct pt_regs *regs);
void pagefault_out_of_memory(void);

#define fault_signal_pending(fault, regs) (false)

#define PERF_COUNT_SW_PAGE_FAULTS 2
#define perf_sw_event(event, count, regs, addr) ((void) 0)

/* Code that must not wait for a page says so; the checks set the variable. */
extern bool standin_faults_disabled;

#define faulthandler_disabled() (standin_faults_disabled)

/* The exception table: the pairs that mm/uaccess.S leaves in its data */
struct exception_table_entry
{
    unsigned long insn;
    unsigned long fixup;
};

const struct exception_table_entry *search_exception_tables(unsigned long addr);
int fixup_exception(struct pt_regs *regs);

/* Signals */

#define SIGBUS  7
#define SIGSEGV 11

#define SEGV_MAPERR 1
#define SEGV_ACCERR 2
#define BUS_ADRERR  2

void force_sig_fault(int signo, int code, void *addr);

/* Interrupts and the Common Entry Code */

typedef struct
{
    int unused;
} irqentry_state_t;

irqentry_state_t irqentry_enter(struct pt_regs *regs);
void irqentry_exit(struct pt_regs *regs, irqentry_state_t state);

void local_irq_enable(void);
void local_irq_disable(void);

#endif
