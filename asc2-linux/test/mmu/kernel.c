/*
    The stand-in for the kernel in the test of the memory code: a pool of
    pages, address spaces with a handler of faults that does what the common
    code of the kernel does with the entries of a page table, tasks that run
    code in user mode, and the functions that head.S and entry.S call.

    The handler here, `handle_mm_fault`, changes an entry only with the
    functions of the port's asm/pgtable.h and in the steps of the kernel's
    mm/memory.c, which the comments name. So the code of the port meets in
    the test what it will meet in the kernel: a fault, the common code's
    answer in the table, and the access made again by the chip.
*/

#include <stdarg.h>

#include <kernel.h>

#include <asm/asm-offsets.h>
#include <asm/machine.h>
#include <asm/mmu_context.h>
#include <asm/pgalloc.h>
#include <asm/ptrace.h>
#include <asm/traps.h>

#include "standin.h"

#define THREAD_SIZE _THREAD_SIZE

/* In head.S and entry.S */
void ret_from_fork_asm(void);
struct task_struct *__switch_to(struct task_struct *prev, struct task_struct *next);

/* In console.s of the C tests */
void put_char(int c);

/* In boot.s: the edges of the exception table */
extern const struct exception_table_entry __start___ex_table[];
extern const struct exception_table_entry __stop___ex_table[];

/* What head.S and entry.S name. The command line has a value, as in the
   kernel, so that it is not among the variables that head.S clears after it
   has copied the line. */
unsigned long init_thread_union[THREAD_SIZE / sizeof(unsigned long)];
unsigned long loader_ram_size;
char boot_command_line[_COMMAND_LINE_SIZE + 1] = "?";
struct task_struct *current_task;

struct mm_struct init_mm = { .pgd = swapper_pg_dir };

struct standin_counts standin;
bool standin_faults_disabled;
unsigned long standin_user_flags = CPU_FLAG_U;

/* The area whose fault has failed last, as the test has asked. */
static struct vm_area_struct *failed_area;

/* The words that `__switch_to` pops, as in process.c of the kernel. */
struct switch_frame
{
    unsigned long r4;
    unsigned long r5;
    unsigned long r6;
    unsigned long r7;
    unsigned long fp;
    unsigned long lr;
};

static struct task_struct main_task;
static struct task_struct program_task;
static unsigned long program_stack[THREAD_SIZE / sizeof(unsigned long)];

/* The code in user mode has ended, by itself or by a signal. */
static bool is_program_done;
static unsigned long program_result;

/* Printing */

static void print_number(unsigned long value, unsigned base, int width)
{
    char digits[32];
    int count = 0;

    do {
        digits[count++] = "0123456789abcdef"[value % base];
        value /= base;
    } while (value != 0);
    while (count < width) {
        digits[count++] = '0';
    }
    while (count > 0) {
        put_char(digits[--count]);
    }
}

/* Knows `%s`, `%d`, `%lu`, `%lx` and `%08lx`: what the code and the checks
   print. */
void standin_printf(const char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    for (; *fmt != '\0'; ++fmt) {
        int width = 0;

        if (*fmt != '%') {
            put_char(*fmt);
            continue;
        }
        ++fmt;
        if (*fmt == '0') {
            ++fmt;
            width = *fmt++ - '0';
        }
        if (*fmt == 'l') {
            ++fmt;
        }
        if (*fmt == 's') {
            const char *text = va_arg(args, const char *);
            while (*text != '\0') {
                put_char(*text++);
            }
        } else if (*fmt == 'x') {
            print_number(va_arg(args, unsigned long), 16, width);
        } else {
            print_number(va_arg(args, unsigned long), 10, width);
        }
    }
    va_end(args);
}

void *memset(void *dst, int value, size_t size)
{
    char *bytes = dst;

    while (size-- > 0) {
        *bytes++ = (char) value;
    }
    return dst;
}

void *memcpy(void *dst, const void *src, size_t size)
{
    char *to = dst;
    const char *from = src;

    while (size-- > 0) {
        *to++ = *from++;
    }
    return dst;
}

/* The Pool of Pages */

/* The pages lie one after another from the first multiple of the page size
   in `pool`. A page is named to the port by a `struct page`, and here that
   is the count of the entries that show the page. */
struct page
{
    int count;
};

static char pool[(STANDIN_PAGES + 1) * PAGE_SIZE];
static struct page pages[STANDIN_PAGES];
static unsigned pages_used;

static char *pool_base(void)
{
    return (char *) (((unsigned long) pool + PAGE_SIZE - 1) & PAGE_MASK);
}

void *standin_alloc_page(void)
{
    char *page;

    if (pages_used == STANDIN_PAGES) {
        standin_printf("FAILED  the pool of the test has no page left\n");
        halt(1);
    }
    page = pool_base() + pages_used * PAGE_SIZE;
    pages[pages_used++].count = 1;
    memset(page, 0, PAGE_SIZE);
    return page;
}

unsigned long standin_page_to_phys(struct page *page)
{
    return __pa(pool_base() + (page - pages) * PAGE_SIZE);
}

/* A page outside the pool, such as one of the boot ROM, has no count. */
struct page *standin_pfn_to_page(unsigned long pfn)
{
    unsigned long first = __pa(pool_base()) >> PAGE_SHIFT;

    return pfn >= first && pfn < first + STANDIN_PAGES ? &pages[pfn - first] : NULL;
}

static struct page *virt_page(void *addr)
{
    return standin_pfn_to_page(__pa(addr) >> PAGE_SHIFT);
}

/* The TLB */

void local_flush_tlb_all(void)
{
    ++standin.tlb_flushes;
    write_cr3(read_cr3());
}

void flush_tlb_mm(struct mm_struct *mm)
{
    if (mm == current->active_mm) {
        local_flush_tlb_all();
    }
}

void flush_tlb_page(struct vm_area_struct *vma, unsigned long addr)
{
    flush_tlb_mm(vma->vm_mm);
}

/* Address Spaces */

struct vm_area_struct *standin_add_area(struct mm_struct *mm, unsigned long start, unsigned long end,
                                        vm_flags_t flags, void *backing)
{
    struct vm_area_struct *area = &mm->areas[mm->area_count++];

    area->vm_start = start;
    area->vm_end = end;
    area->vm_flags = flags;
    area->vm_mm = mm;
    area->backing = backing;
    area->failure = 0;
    return area;
}

/* The kernel's function also grows the stack down to the address and takes
   care that a fault of the kernel cannot wait for the lock for ever. */
struct vm_area_struct *lock_mm_and_find_vma(struct mm_struct *mm, unsigned long addr, struct pt_regs *regs)
{
    for (unsigned i = 0; i < mm->area_count; ++i) {
        if (addr >= mm->areas[i].vm_start && addr < mm->areas[i].vm_end) {
            ++mm->lock_depth;
            return &mm->areas[i];
        }
    }
    return NULL;
}

void mmap_read_unlock(struct mm_struct *mm)
{
    --mm->lock_depth;
}

pte_t *standin_pte(struct mm_struct *mm, unsigned long addr)
{
    pmd_t *pmd = (pmd_t *) &mm->pgd[addr >> PGDIR_SHIFT];

    if (pmd_none(*pmd)) {
        return NULL;
    }
    return (pte_t *) pmd_page_vaddr(*pmd) + ((addr >> PAGE_SHIFT) & (PTRS_PER_PTE - 1));
}

/* The entry of the address, in a second table that is made if the address
   has none: `__pte_alloc` of the kernel. */
static pte_t *pte_alloc(struct mm_struct *mm, unsigned long addr)
{
    pmd_t *pmd = (pmd_t *) &mm->pgd[addr >> PGDIR_SHIFT];

    if (pmd_none(*pmd)) {
        pmd_populate(mm, pmd, virt_page(standin_alloc_page()));
    }
    return standin_pte(mm, addr);
}

/* Maps a page at an address of the kernel's own, for every address space:
   what `vmap` of the kernel does with a page of `vmalloc`. */
void standin_map_kernel(unsigned long addr, void *page)
{
    set_pte(standin_pte(&init_mm, addr), pfn_pte(__pa(page) >> PAGE_SHIFT, PAGE_KERNEL));
}

/* Gives the address space `to` the page that `from` has at the address, as
   `fork` does for memory of the program's own: neither may write the page
   from now on, and the entry of the child is old. (`__copy_present_ptes`) */
void standin_share(struct mm_struct *from, struct mm_struct *to, unsigned long addr)
{
    pte_t *src = standin_pte(from, addr);
    pte_t *dst = pte_alloc(to, addr);
    pte_t entry;

    set_pte(src, pte_wrprotect(*src));
    entry = pte_mkold(*src);
    set_pte(dst, entry);
    ++pte_page(entry)->count;
    flush_tlb_mm(from);
}

vm_fault_t handle_mm_fault(struct vm_area_struct *vma, unsigned long addr, unsigned int flags, struct pt_regs *regs)
{
    pte_t *ptep;
    pte_t entry;

    ++standin.mm_faults;
    standin.fault_flags = flags;
    standin.interrupts_in_fault = (read_flags() & CPU_FLAG_I) != 0;
    if (vma->failure != 0) {
        failed_area = vma;
        return vma->failure;
    }

    ptep = pte_alloc(vma->vm_mm, addr);
    entry = *ptep;

    /* A page that the address space has not had yet: a new one of the
       program's own, or the page of the file. (`do_anonymous_page`,
       `do_fault`) */
    if (pte_none(entry)) {
        char *page = vma->backing != NULL ? (char *) vma->backing + ((addr - vma->vm_start) & PAGE_MASK)
                                          : standin_alloc_page();

        entry = pfn_pte(__pa(page) >> PAGE_SHIFT, vm_get_page_prot(vma->vm_flags));
        entry = pte_sw_mkyoung(entry);
        if (flags & FAULT_FLAG_WRITE) {
            entry = pte_mkwrite_novma(pte_mkdirty(entry));
        }
        set_pte(ptep, entry);
        update_mmu_cache(vma, addr, ptep);
        return 0;
    }

    /* The test has no swap. */
    if (!pte_present(entry)) {
        return VM_FAULT_SIGBUS;
    }

    if (flags & FAULT_FLAG_WRITE) {
        /* A write to a page that the program may write and its entry does
           not allow: the page is the program's alone now, or the program
           gets its own copy. (`do_wp_page`) */
        if (!pte_write(entry)) {
            struct page *old = pte_page(entry);

            if (old != NULL && old->count > 1) {
                char *copy = standin_alloc_page();

                memcpy(copy, __va(pte_pfn(entry) << PAGE_SHIFT), PAGE_SIZE);
                --old->count;
                entry = pfn_pte(__pa(copy) >> PAGE_SHIFT, vm_get_page_prot(vma->vm_flags));
                ++standin.copies;
            }
            entry = pte_mkyoung(entry);
            entry = pte_mkwrite_novma(pte_mkdirty(entry));
            set_pte(ptep, entry);
            flush_tlb_page(vma, addr);
            update_mmu_cache(vma, addr, ptep);
            return 0;
        }
        entry = pte_mkdirty(entry);
    }

    /* The page is there and the access is allowed: the entry was old or
       clean, or the chip remembered less than the entry says.
       (`handle_pte_fault`, `ptep_set_access_flags`) */
    entry = pte_mkyoung(entry);
    if (pte_val(entry) != pte_val(*ptep)) {
        set_pte(ptep, entry);
        flush_tlb_page(vma, addr);
        update_mmu_cache(vma, addr, ptep);
    } else if (flags & FAULT_FLAG_WRITE) {
        flush_tlb_page(vma, addr);
    }
    return 0;
}

/* The kernel ends a program to get memory back. Here the area that had no
   memory has it from now on, and the program that tries again goes on. */
void pagefault_out_of_memory(void)
{
    ++standin.out_of_memory;
    failed_area->failure = 0;
}

/* The Exception Table */

const struct exception_table_entry *search_exception_tables(unsigned long addr)
{
    const struct exception_table_entry *entry;

    for (entry = __start___ex_table; entry < __stop___ex_table; ++entry) {
        if (entry->insn == addr) {
            return entry;
        }
    }
    return NULL;
}

/* Signals and the End of the Kernel */

void force_sig_fault(int signo, int code, void *addr)
{
    ++standin.signals;
    standin.signo = signo;
    standin.code = code;
    standin.signal_addr = (unsigned long) addr;
}

void die(struct pt_regs *regs, const char *str)
{
    standin_printf("FAILED  the kernel has died: %s, ip %08lx, addr %08lx, cause %08lx\n", str, regs->ip,
                   regs->addr, regs->cause);
    halt(1);
    for (;;) {
    }
}

/* Interrupts and the Common Entry Code */

irqentry_state_t irqentry_enter(struct pt_regs *regs)
{
    irqentry_state_t state = { 0 };

    ++standin.entries;
    return state;
}

void irqentry_exit(struct pt_regs *regs, irqentry_state_t state)
{
    ++standin.exits;
    if (read_flags() & CPU_FLAG_I) {
        ++standin.exits_with_interrupts_on;
    }
}

/* Tasks */

static struct pt_regs *task_regs(struct task_struct *task)
{
    return (struct pt_regs *) ((char *) task->stack + THREAD_SIZE) - 1;
}

void standin_use_mm(struct mm_struct *mm)
{
    struct mm_struct *prev = main_task.active_mm;

    main_task.mm = mm;
    main_task.active_mm = mm;
    program_task.mm = mm;
    program_task.active_mm = mm;
    switch_mm(prev, mm, &main_task);
}

/* Runs code in user mode from `ip` on, with `r1` and `r2` as given and the
   stack pointer at `sp`, until the code ends with `int 0x81` or a signal
   ends it. The result is its `r0`, or -1 after a
   signal. The task of the code is made as `copy_thread` of the kernel makes
   one, and the caller sleeps in `__switch_to` meanwhile. */
unsigned long standin_run_user(unsigned long ip, unsigned long r1, unsigned long r2, unsigned long sp)
{
    struct pt_regs *regs;
    struct switch_frame *frame;

    program_task.stack = program_stack;
    regs = task_regs(&program_task);
    frame = (struct switch_frame *) regs - 1;

    memset(frame, 0, sizeof(*frame));
    memset(regs, 0, sizeof(*regs));
    frame->lr = (unsigned long) ret_from_fork_asm;
    regs->ip = ip;
    regs->r1 = r1;
    regs->r2 = r2;
    regs->sp = sp;
    regs->flags = standin_user_flags;
    program_task.thread.sp = (unsigned long) frame;

    is_program_done = false;
    program_result = (unsigned long) -1;
    __switch_to(&main_task, &program_task);
    return program_result;
}

static void end_program(unsigned long result)
{
    program_result = result;
    is_program_done = true;
    __switch_to(&program_task, &main_task);
}

void ret_from_fork(struct task_struct *prev, int (*fn)(void *), void *fn_arg, struct pt_regs *regs)
{
}

/* What `do_exception` of the port's traps.c does with an exception that is
   one of memory. A program that got a signal does not run on. */
void do_exception(struct pt_regs *regs)
{
    unsigned long vector = regs_vector(regs);
    unsigned signals = standin.signals;

    standin.cause = regs->cause;
    if (vector == CPU_EXCPT_PAGE_FAULT) {
        ++standin.page_faults;
    }

    if (vector == CPU_EXCPT_PAGE_FAULT ||
        (vector == CPU_EXCPT_BUS_ERROR && user_mode(regs) && regs->addr >= KERN_BASE)) {
        do_page_fault(regs);
    } else if (user_mode(regs) || !fixup_exception(regs)) {
        die(regs, "an exception that the test does not expect");
    }

    if (standin.signals != signals && user_mode(regs)) {
        end_program((unsigned long) -1);
    }
}

void do_int(struct pt_regs *regs)
{
    end_program(regs->r0);
}

void do_irq(struct pt_regs *regs)
{
}

void standin_init(void)
{
    current_task = &main_task;
    main_task.mm = NULL;
    main_task.active_mm = &init_mm;
}
