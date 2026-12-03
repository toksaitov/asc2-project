/*
    The test of the memory code of Linux for Alm, before a compiler for the
    kernel exists.

    TinyCC builds mm/fault.c, mm/extable.c, mm/pgtable.c and mm/init.c of the
    port as they are, with kernel.h in the place of the kernel's headers, and
    `asa` assembles head.S and entry.S as the kernel with the MMU has them
    and mm/uaccess.S. They are linked with kernel.c, the stand-in for the
    rest of the kernel, and with this file, which is `start_kernel`: it
    makes two address spaces, runs code in user mode and reads and writes
    its memory as a system call does, and prints a line for each thing that
    the code of the port must do. The image runs on the emulator, so the
    page tables are read by the chip that the kernel is written for.
*/

#include <kernel.h>

#include <asm/machine.h>
#include <asm/mmu_context.h>
#include <asm/pgalloc.h>
#include <asm/processor.h>
#include <asm/ptrace.h>

#include "standin.h"

#define PASS_CODE 0x600d

/* The address space of the test */
#define CODE    0x00400000UL // the page of boot.s with the code of user mode
#define ALIAS   0x00500000UL // the same page a second time
#define DATA    0x10000000UL // memory of the program's own, which it may write
#define FILE    0x20000000UL // two pages of a file that is shared, which it may write
#define RDONLY  0x30000000UL // memory that it may read
#define NOACC   0x40000000UL // memory that it may not use
#define NOWHERE 0x50000000UL // no area
#define BROKEN  0x60000000UL // a page that cannot be read from its file
#define NOROOM  0x60001000UL // a page that the kernel has no memory for
#define STACK   (TASK_SIZE - 4 * PAGE_SIZE)

#define DATA_PAGES 16
#define DATA_END   (DATA + DATA_PAGES * PAGE_SIZE)

/* The bits of an entry that the chip reads */
#define CHIP_BITS (PTE_P | PTE_W | PTE_U)

static struct mm_struct mm_a;
static struct mm_struct mm_b;
static struct vm_area_struct *no_room_area;

static char *file_pages;

static int failures;

static void check(const char *name, int is_right)
{
    standin_printf("%s%s\n", is_right ? "ok      " : "FAILED  ", name);
    if (!is_right) {
        ++failures;
    }
}

static int are_equal(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

/* The address of a function of boot.s in the page at `base`. */
static unsigned long user_code(unsigned long base, void (*fn)(void))
{
    return base + ((unsigned long) fn & ~PAGE_MASK);
}

static unsigned long run(void (*fn)(void), unsigned long r1, unsigned long r2)
{
    return standin_run_user(user_code(CODE, fn), r1, r2, TASK_SIZE);
}

/* What a system call does to read or to write a word of the program. */
static unsigned long get_word(unsigned long addr, unsigned long *word)
{
    return __copy_user(word, (const void *) addr, sizeof(*word));
}

static unsigned long put_word(unsigned long addr, unsigned long word)
{
    return __copy_user((void *) addr, &word, sizeof(word));
}

static unsigned fault_level(void)
{
    return (standin.cause >> CPU_CAUSE_LVL_SHIFT) & 0x3;
}

static int got_signal(unsigned signals_before, int signo, int code, unsigned long addr)
{
    return standin.signals == signals_before + 1 && standin.signo == signo && standin.code == code &&
           standin.signal_addr == addr;
}

static void check_start(void)
{
    int is_empty = 1;

    check("paging is on, and the control register is the kernel's",
          read_cr0() == KERNEL_CR0 && (KERNEL_CR0 & CPU_CTRL_P) != 0);
    check("the chip reads the top table of the kernel", read_cr3() == __pa(swapper_pg_dir));
    check("the command line is read through the window", are_equal(boot_command_line, "console=test"));
    check("the amount of RAM of the loader is kept", loader_ram_size == 0x800000);

    for (unsigned i = 0; i < PTRS_PER_PGD; ++i) {
        if (pgd_val(swapper_pg_dir[i]) != 0) {
            is_empty = 0;
        }
    }
    check("the top table of the kernel starts empty", is_empty);
    check("the addresses of vmalloc lie between those of a program and the window",
          TASK_SIZE == 0x70000000 && VMALLOC_START >= TASK_SIZE && VMALLOC_END <= KERN_BASE &&
          VMALLOC_END > VMALLOC_START && PAGE_OFFSET == KERN_BASE);
}

static void check_tables(void)
{
    int are_tables_right = 1;
    int is_new_table_right = 1;

    paging_init();
    for (unsigned i = 0; i < PTRS_PER_PGD; ++i) {
        pmd_t pmd = __pmd(pgd_val(swapper_pg_dir[i]));
        unsigned long addr = (unsigned long) i << PGDIR_SHIFT;

        if (addr >= VMALLOC_START && addr < VMALLOC_END ? !pmd_present(pmd) || pmd_bad(pmd) : !pmd_none(pmd)) {
            are_tables_right = 0;
        }
    }
    check("the addresses of vmalloc have their second tables, and no other address has one", are_tables_right);

    mm_a.pgd = pgd_alloc(&mm_a);
    mm_b.pgd = pgd_alloc(&mm_b);
    for (unsigned i = 0; i < PTRS_PER_PGD; ++i) {
        unsigned long expected = i < USER_PTRS_PER_PGD ? 0 : pgd_val(swapper_pg_dir[i]);

        if (pgd_val(mm_a.pgd[i]) != expected || pgd_val(mm_b.pgd[i]) != expected) {
            is_new_table_right = 0;
        }
    }
    check("a new top table has no page of a program and the second tables of the kernel",
          mm_a.pgd != mm_b.pgd && is_new_table_right);
}

/* The rule of asm/pgtable.h for the bits that the chip reads. */
static void check_entries(void)
{
    pte_t rdonly = pfn_pte(5, PAGE_READONLY);
    pte_t clean = pfn_pte(5, PAGE_SHARED);
    pte_t dirty = pte_mkdirty(clean);
    pte_t old = pte_mkold(dirty);
    pte_t none = pfn_pte(5, PAGE_NONE);
    pte_t changed = pte_modify(old, PAGE_READONLY);
    pte_t kept = pte_wrprotect(dirty);
    pte_t swap = __swp_entry_to_pte(__swp_entry(3, 0x1234));
    pte_t exclusive = pte_swp_mkexclusive(swap);

    check("a page that may be read is shown to the chip without the right to write",
          (pte_val(rdonly) & CHIP_BITS) == (PTE_P | PTE_U) && pte_present(rdonly) && !pte_write(rdonly));
    check("a page that may be written is clean at first, and the chip may not write it",
          (pte_val(clean) & CHIP_BITS) == (PTE_P | PTE_U) && pte_write(clean) && !pte_dirty(clean));
    check("a dirty page that may be written is one that the chip may write",
          (pte_val(dirty) & CHIP_BITS) == (PTE_P | PTE_W | PTE_U) && pte_dirty(dirty));
    check("an old page is hidden from the chip, and the kernel knows all of it still",
          (pte_val(old) & (PTE_P | PTE_W)) == 0 && pte_present(old) && !pte_young(old) && pte_dirty(old) &&
          pte_write(old) && pte_pfn(old) == 5);
    check("a page that is young again is shown as before", pte_val(pte_mkyoung(old)) == pte_val(dirty));
    check("a page without the right to read is never shown to the chip",
          pte_present(none) && pte_young(none) && (pte_val(none) & PTE_P) == 0 &&
          (pte_val(pte_mkwrite_novma(pte_mkdirty(pte_mkyoung(none)))) & (PTE_P | PTE_W)) == 0);
    check("a page of the kernel is not for user mode",
          (pte_val(pfn_pte(5, PAGE_KERNEL)) & CHIP_BITS) == (PTE_P | PTE_W));
    check("a change of the protection keeps the page and what is known of it",
          pte_pfn(changed) == 5 && pte_dirty(changed) && !pte_young(changed) && !pte_write(changed) &&
          (pte_val(changed) & PTE_P) == 0 &&
          (pte_val(pte_mkyoung(changed)) & CHIP_BITS) == (PTE_P | PTE_U));
    check("a page that loses the right to write stays dirty",
          pte_dirty(kept) && !pte_write(kept) && (pte_val(kept) & CHIP_BITS) == (PTE_P | PTE_U));
    check("an entry of swap is neither present nor empty, and the chip ignores it",
          !pte_present(swap) && !pte_none(swap) && (pte_val(swap) & PTE_P) == 0 &&
          __swp_type(__pte_to_swp_entry(swap)) == 3 && __swp_offset(__pte_to_swp_entry(swap)) == 0x1234);
    check("the mark of a page of one program alone leaves an entry of swap as it is",
          !pte_swp_exclusive(swap) && pte_swp_exclusive(exclusive) && !pte_present(exclusive) &&
          (pte_val(exclusive) & PTE_P) == 0 && __swp_type(__pte_to_swp_entry(exclusive)) == 3 &&
          __swp_offset(__pte_to_swp_entry(exclusive)) == 0x1234 &&
          pte_val(pte_swp_clear_exclusive(exclusive)) == pte_val(swap));
    check("memory of a program's own is mapped without the right to write, and a shared file with it",
          pgprot_val(vm_get_page_prot(VM_READ | VM_WRITE)) == pgprot_val(PAGE_COPY) &&
          pgprot_val(vm_get_page_prot(VM_SHARED | VM_READ | VM_WRITE)) == pgprot_val(PAGE_SHARED) &&
          pgprot_val(vm_get_page_prot(VM_NONE)) == pgprot_val(PAGE_NONE) &&
          pgprot_val(vm_get_page_prot(VM_WRITE)) == pgprot_val(PAGE_COPY));
}

static void make_address_spaces(void)
{
    void *code = (void *) ((unsigned long) user_read & PAGE_MASK);

    file_pages = standin_alloc_page();
    standin_alloc_page();

    standin_add_area(&mm_a, CODE, CODE + PAGE_SIZE, VM_READ | VM_EXEC, code);
    standin_add_area(&mm_a, ALIAS, ALIAS + PAGE_SIZE, VM_READ | VM_EXEC, code);
    standin_add_area(&mm_a, DATA, DATA_END, VM_READ | VM_WRITE, NULL);
    standin_add_area(&mm_a, FILE, FILE + 2 * PAGE_SIZE, VM_SHARED | VM_READ | VM_WRITE, file_pages);
    standin_add_area(&mm_a, RDONLY, RDONLY + PAGE_SIZE, VM_READ, NULL);
    standin_add_area(&mm_a, NOACC, NOACC + PAGE_SIZE, VM_NONE, NULL);
    standin_add_area(&mm_a, BROKEN, BROKEN + PAGE_SIZE, VM_READ, NULL)->failure = VM_FAULT_SIGBUS;
    standin_add_area(&mm_a, STACK, TASK_SIZE, VM_READ | VM_WRITE, NULL);

    standin_add_area(&mm_b, CODE, CODE + PAGE_SIZE, VM_READ | VM_EXEC, code);
    standin_add_area(&mm_b, DATA, DATA_END, VM_READ | VM_WRITE, NULL);
    standin_add_area(&mm_b, FILE, FILE + 2 * PAGE_SIZE, VM_SHARED | VM_READ | VM_WRITE, file_pages);
    no_room_area = standin_add_area(&mm_b, NOROOM, NOROOM + PAGE_SIZE, VM_READ | VM_WRITE, NULL);
}

/* The faults that are no errors: a new page, the first write to a clean
   page and the first use of an old one. */
static void check_repairs(void)
{
    unsigned faults = standin.page_faults;
    unsigned long word = 1;
    pte_t *ptep;

    standin_use_mm(&mm_a);
    check("a switch of the address space names its top table to the chip", read_cr3() == __pa(mm_a.pgd));

    check("a program runs from a page of its file and reads zero from new memory", run(user_read, DATA, 0) == 0);
    check("its first instruction and its first read have faulted once each",
          standin.page_faults == faults + 2 && standin.mm_faults == faults + 2 &&
          standin.fault_flags == (FAULT_FLAG_DEFAULT | FAULT_FLAG_USER));
    ptep = standin_pte(&mm_a, DATA);
    check("the new page is young and clean, and the chip may not write it",
          pte_young(*ptep) && !pte_dirty(*ptep) && (pte_val(*ptep) & CHIP_BITS) == (PTE_P | PTE_U));

    faults = standin.page_faults;
    check("the program writes the page", run(user_write, DATA, 0x11112222) == 0);
    check("the first write to a clean page has faulted once, as a refused write",
          standin.page_faults == faults + 1 && (standin.cause & CPU_CAUSE_W) != 0 &&
          (standin.cause & CPU_CAUSE_P) != 0 && (standin.fault_flags & FAULT_FLAG_WRITE) != 0);
    check("the page is dirty now, and the chip may write it",
          pte_dirty(*ptep) && (pte_val(*ptep) & CHIP_BITS) == (PTE_P | PTE_W | PTE_U));
    check("a second write and a read fault no more",
          run(user_write, DATA, 0x33334444) == 0 && run(user_read, DATA, 0) == 0x33334444 &&
          standin.page_faults == faults + 1);

    /* What the kernel does when it looks for pages that nobody uses
       (`ptep_clear_flush_young`) */
    set_pte(ptep, pte_mkold(*ptep));
    flush_tlb_mm(&mm_a);
    faults = standin.page_faults;
    check("the first use of an old page faults once and makes it young",
          run(user_read, DATA, 0) == 0x33334444 && standin.page_faults == faults + 1 &&
          (standin.cause & CPU_CAUSE_P) == 0 && pte_young(*ptep) && pte_dirty(*ptep) &&
          run(user_read, DATA, 0) == 0x33334444 && standin.page_faults == faults + 1);

    faults = standin.page_faults;
    check("a program gets a page of its stack on its first push",
          standin_run_user(user_code(CODE, user_stack), 0, 0x55556666, TASK_SIZE) == 0x55556666 &&
          standin.page_faults == faults + 1 && get_word(TASK_SIZE - 4, &word) == 0 && word == 0x55556666);

    faults = standin.page_faults;
    check("a program runs a second view of its code, which faults as a fetch",
          standin_run_user(user_code(CODE, user_jump), user_code(ALIAS, user_read), 0, TASK_SIZE) ==
          *(unsigned long *) user_read &&
          standin.page_faults == faults + 1 && (standin.cause & CPU_CAUSE_F) != 0 &&
          (standin.fault_flags & FAULT_FLAG_INSTRUCTION) != 0);
}

/* The kernel reads and writes the memory of a program, as for a system
   call, through mm/uaccess.S. */
static void check_kernel_access(void)
{
    unsigned faults = standin.page_faults;
    unsigned signals = standin.signals;
    unsigned long word = 1;
    char bytes[12] = "abcdefghijkl";
    char back[12];

    check("the kernel reads a page of a program that was not there",
          get_word(FILE, &word) == 0 && word == 0 && standin.page_faults == faults + 1 &&
          (standin.fault_flags & FAULT_FLAG_USER) == 0 && (standin.cause & CPU_CAUSE_U) == 0);
    check("a write of the kernel to a clean page of a program faults and makes the page dirty",
          put_word(FILE, 0x77778888) == 0 && standin.page_faults == faults + 2 &&
          (standin.cause & (CPU_CAUSE_W | CPU_CAUSE_P)) == (CPU_CAUSE_W | CPU_CAUSE_P) &&
          pte_dirty(*standin_pte(&mm_a, FILE)) && *(unsigned long *) file_pages == 0x77778888);
    check("the program reads what the kernel wrote", run(user_read, FILE, 0) == 0x77778888);

    faults = standin.page_faults;
    check("a copy by bytes that leaves the memory of a program tells how much is left",
          __copy_user((void *) (DATA_END - 6), bytes, 12) == 6 && standin.page_faults == faults + 2 &&
          __copy_user(back, (const void *) (DATA_END - 6), 12) == 6 && back[0] == 'a' && back[5] == 'f');
    check("a copy by words does", __copy_user((void *) (DATA_END - 8), bytes, 12) == 4 &&
          __copy_user(back, (const void *) (DATA_END - 8), 8) == 0 && back[0] == 'a' && back[7] == 'h');
    check("a copy between addresses that are no multiples of 4 copies every byte",
          __copy_user((void *) (DATA + PAGE_SIZE - 5), bytes, 12) == 0 &&
          __copy_user(back, (const void *) (DATA + PAGE_SIZE - 5), 12) == 0 && back[0] == 'a' && back[4] == 'e' &&
          back[5] == 'f' && back[11] == 'l');
    check("the clearing of memory stops at the end of the program's and clears up to there",
          __clear_user((void *) (DATA_END - 5), 9) == 4 && __copy_user(back, (const void *) (DATA_END - 8), 8) == 0 &&
          back[2] == 'c' && back[3] == 0 && back[7] == 0 && __clear_user((void *) (DATA_END - 8), 8) == 0 &&
          __copy_user(back, (const void *) (DATA_END - 8), 8) == 0 && back[0] == 0 && back[2] == 0);

    check("the kernel reads nothing where a program has no memory", get_word(NOWHERE, &word) == sizeof(word));
    check("the kernel writes nothing where a program may only read",
          get_word(RDONLY, &word) == 0 && put_word(RDONLY, 1) == sizeof(word) && get_word(RDONLY, &word) == 0 &&
          word == 0);
    check("the kernel reads nothing where a program may not read", get_word(NOACC, &word) == sizeof(word));
    check("the kernel reads nothing from a page that its file cannot give", get_word(BROKEN, &word) == sizeof(word));

    faults = standin.mm_faults;
    standin_faults_disabled = true;
    check("code that may not wait for a page gets none",
          get_word(DATA + 4 * PAGE_SIZE, &word) == sizeof(word) && standin.mm_faults == faults);
    standin_faults_disabled = false;
    check("and gets it once it may wait", get_word(DATA + 4 * PAGE_SIZE, &word) == 0 && standin.mm_faults == faults + 1);

    check("no failed access of the kernel has sent a signal", standin.signals == signals);
}

/* The faults that are errors of the program. */
static void check_signals(void)
{
    unsigned signals = standin.signals;
    unsigned faults = standin.page_faults;

    check("a read where a program has no memory gets SIGSEGV for an address without a page",
          run(user_read, NOWHERE, 0) == (unsigned long) -1 && got_signal(signals, SIGSEGV, SEGV_MAPERR, NOWHERE));
    signals = standin.signals;
    check("a read of the address 0 does", run(user_read, 0, 0) == (unsigned long) -1 &&
          got_signal(signals, SIGSEGV, SEGV_MAPERR, 0));
    signals = standin.signals;
    check("a write to the code of the program gets SIGSEGV for an access that is not allowed",
          run(user_write, CODE, 0) == (unsigned long) -1 && got_signal(signals, SIGSEGV, SEGV_ACCERR, CODE) &&
          *(unsigned long *) user_read != 0);
    signals = standin.signals;
    check("a write to memory that may only be read does", run(user_write, RDONLY, 1) == (unsigned long) -1 &&
          got_signal(signals, SIGSEGV, SEGV_ACCERR, RDONLY) && run(user_read, RDONLY, 0) == 0);
    signals = standin.signals;
    check("a read of memory that may not be used does", run(user_read, NOACC, 0) == (unsigned long) -1 &&
          got_signal(signals, SIGSEGV, SEGV_ACCERR, NOACC));
    signals = standin.signals;
    check("a jump to an address without a page gets SIGSEGV for the fetch",
          run(user_jump, NOWHERE, 0) == (unsigned long) -1 && got_signal(signals, SIGSEGV, SEGV_MAPERR, NOWHERE) &&
          (standin.cause & CPU_CAUSE_F) != 0);
    signals = standin.signals;
    check("a read of a page that its file cannot give gets SIGBUS",
          run(user_read, BROKEN, 0) == (unsigned long) -1 && got_signal(signals, SIGBUS, BUS_ADRERR, BROKEN));

    signals = standin.signals;
    faults = standin.page_faults;
    check("a read of the kernel's window, a bus error of the chip, gets SIGSEGV",
          run(user_read, (unsigned long) &failures, 0) == (unsigned long) -1 &&
          got_signal(signals, SIGSEGV, SEGV_MAPERR, (unsigned long) &failures) && standin.page_faults == faults);
}

/* The addresses of the kernel below its window, and two address spaces. */
static void check_address_spaces(void)
{
    unsigned long *page = standin_alloc_page();
    unsigned long *mapped = (unsigned long *) (VMALLOC_START + PAGE_SIZE);
    unsigned signals = standin.signals;
    unsigned faults;
    unsigned copies;
    unsigned flushes;
    unsigned long word = 0;
    pte_t *ptep;

    standin_map_kernel((unsigned long) mapped, page);
    faults = standin.page_faults;
    mapped[1] = 0x99990000;
    check("the kernel uses a page that it has mapped at an address of vmalloc",
          page[1] == 0x99990000 && standin.page_faults == faults);
    check("a program may not, and gets SIGSEGV", run(user_read, (unsigned long) mapped, 0) == (unsigned long) -1 &&
          got_signal(signals, SIGSEGV, SEGV_MAPERR, (unsigned long) mapped) && (standin.cause & CPU_CAUSE_P) != 0);

    /* What `fork` does: the other address space gets the page of the first,
       and a write of either makes a copy. */
    standin_share(&mm_a, &mm_b, DATA);
    faults = standin.page_faults;
    copies = standin.copies;
    check("after a fork the parent writes its own copy of a page",
          run(user_write, DATA, 0xaaaabbbb) == 0 && standin.page_faults == faults + 1 &&
          standin.copies == copies + 1 && run(user_read, DATA, 0) == 0xaaaabbbb);

    standin_use_mm(&mm_b);
    faults = standin.page_faults;
    check("the kernel's page at the address of vmalloc is in the other address space too",
          read_cr3() == __pa(mm_b.pgd) && mapped[1] == 0x99990000 && standin.page_faults == faults);
    check("the child reads the page as it was, at the same address",
          run(user_read, DATA, 0) == 0x33334444 && standin.copies == copies + 1);
    faults = standin.page_faults;
    check("the child, alone with the page now, writes it with one fault and no copy",
          run(user_write, DATA, 0xccccdddd) == 0 && standin.page_faults == faults + 1 &&
          standin.copies == copies + 1 && run(user_read, DATA, 0) == 0xccccdddd);

    /* The chip remembers the page as one that it may not write, and the
       table allows the write since: a fault that the table cannot explain. */
    check("the child reads a page of the shared file", run(user_read, FILE + PAGE_SIZE, 0) == 0);
    ptep = standin_pte(&mm_b, FILE + PAGE_SIZE);
    set_pte(ptep, pte_mkdirty(*ptep));
    faults = standin.page_faults;
    flushes = standin.tlb_flushes;
    check("a write that the TLB refuses and the table allows faults once and is made",
          run(user_write, FILE + PAGE_SIZE, 0xeeeeffff) == 0 && standin.page_faults == faults + 1 &&
          (standin.cause & CPU_CAUSE_P) != 0 && fault_level() == 0 &&
          *(unsigned long *) (file_pages + PAGE_SIZE) == 0xeeeeffff);
    check("the handler has emptied the TLB for it before it asked the common code",
          standin.tlb_flushes == flushes + 2);

    /* No memory for a page: the kernel makes room, and the program tries
       again. A system call gets its error at once. */
    no_room_area->failure = VM_FAULT_OOM;
    check("the kernel reads nothing from a page that it has no memory for",
          get_word(NOROOM, &word) == sizeof(word) && standin.out_of_memory == 0);
    check("a program waits until the kernel has made room for the page",
          run(user_read, NOROOM, 0) == 0 && standin.out_of_memory == 1);

    standin_use_mm(&mm_a);
    check("the parent has its page and the page of the file, after the switch back",
          run(user_read, DATA, 0) == 0xaaaabbbb && run(user_read, FILE + PAGE_SIZE, 0) == 0xeeeeffff);
}

static void check_entry_code(void)
{
    unsigned faults = standin.page_faults;

    standin.interrupts_in_fault = false;
    check("the kernel repairs a fault of its own with interrupts off as they were",
          put_word(DATA + 8 * PAGE_SIZE, 1) == 0 && standin.page_faults == faults + 1 &&
          !standin.interrupts_in_fault);
    standin_user_flags |= CPU_FLAG_I;
    check("and a fault of a program that runs with interrupts on with interrupts on",
          run(user_read, DATA + 9 * PAGE_SIZE, 0) == 0 && standin.page_faults == faults + 2 &&
          standin.interrupts_in_fault);
    standin_user_flags &= ~(unsigned long) CPU_FLAG_I;

    check("the common entry code has heard of both ends of every fault",
          standin.entries == standin.exits && standin.entries == standin.page_faults + 1);
    check("the handler has always left with interrupts off", standin.exits_with_interrupts_on == 0);
    check("no fault has left the lock of an address space held", mm_a.lock_depth == 0 && mm_b.lock_depth == 0);
}

void start_kernel(void)
{
    standin_init();

    check_start();
    check_tables();
    check_entries();
    make_address_spaces();
    check_repairs();
    check_kernel_access();
    check_signals();
    check_address_spaces();
    check_entry_code();

    standin_printf(failures == 0 ? "PASSED\n" : "FAILED\n");
    halt(failures == 0 ? PASS_CODE : 1);
}
