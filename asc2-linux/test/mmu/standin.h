/*
    What kernel.c, the stand-in for the kernel, gives checks.c beside the
    kernel's own names of kernel.h, and the functions of boot.s.
*/

#ifndef STANDIN_H
#define STANDIN_H

#include <kernel.h>

#define STANDIN_PAGES 48 // pages in the pool of the test

/* What has happened since the test began. A check reads the difference. */
struct standin_counts
{
    unsigned page_faults;     // page faults that the chip has raised
    unsigned mm_faults;       // of them, those that reached `handle_mm_fault`
    unsigned fault_flags;     // the flags of the last of these
    unsigned copies;          // pages copied on a write
    unsigned tlb_flushes;
    unsigned signals;
    int signo;                // of the last signal
    int code;
    unsigned long signal_addr;
    unsigned long cause;      // of the last exception
    unsigned out_of_memory;   // calls of `pagefault_out_of_memory`
    bool interrupts_in_fault; // interrupts were on in the last `handle_mm_fault`
    unsigned entries;         // calls of `irqentry_enter`
    unsigned exits;           // calls of `irqentry_exit`
    unsigned exits_with_interrupts_on;
};

extern struct standin_counts standin;

/* The flags of the code that `standin_run_user` runs: user mode, and
   interrupts on if a check asks for them. */
extern unsigned long standin_user_flags;

/* What head.S fills */
extern unsigned long loader_ram_size;
extern char boot_command_line[];

void standin_init(void);
void standin_use_mm(struct mm_struct *mm);
struct vm_area_struct *standin_add_area(struct mm_struct *mm, unsigned long start, unsigned long end,
                                        vm_flags_t flags, void *backing);
pte_t *standin_pte(struct mm_struct *mm, unsigned long addr);
void standin_map_kernel(unsigned long addr, void *page);
void standin_share(struct mm_struct *from, struct mm_struct *to, unsigned long addr);
unsigned long standin_run_user(unsigned long ip, unsigned long r1, unsigned long r2, unsigned long sp);

/* In boot.s. The code that runs in user mode: it names no address of its
   own, so it runs wherever its page is mapped. */
void user_read(void);  // r0 = the word at the address in r1
void user_write(void); // stores r2 at the address in r1
void user_jump(void);  // goes on at the address in r1
void user_stack(void); // pushes r2, pops it into r0

unsigned long read_cr0(void);
unsigned long read_flags(void);
void halt(unsigned code);

/* In mm/uaccess.S of the port */
unsigned long __copy_user(void *to, const void *from, unsigned long n);
unsigned long __clear_user(void *to, unsigned long n);

#endif
