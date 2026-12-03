/*
    The breakpoints of the debug server, and the memory that a debugger sees.

    A breakpoint is the word `GDB_BREAK_WORD`, which the CPU does not know: it
    raises exception 0 with the address of the word in `ip`. The server
    writes the word over an instruction and keeps the instruction. The words
    are in memory only while the kernel runs: the server puts the
    instructions back when it stops and writes the words again when it
    resumes, so a debugger reads the instructions, and the server may call
    any function of the kernel while it is stopped.

    A breakpoint is kept by the physical address of its word. An address
    below `KERN_BASE` is the current process's, so a breakpoint there is in
    the page that this process runs, and it stops every process that shares
    the page: the processes made by `fork` share the text of their program.
    A page that goes back to the free pages takes its breakpoints with it,
    and a copy of a page gets the instructions, not the words.
*/

#include <stddef.h>

#include "sys/debug/gdb.h"
#include "sys/machine.h"
#include "sys/mm/pages.h"
#include "sys/proc/process.h"

#define BREAKS_MAX 32 // words that may hold a breakpoint at once

#define PT_TOP_INDEX(addr)    ((addr) >> 22)
#define PT_SECOND_INDEX(addr) (((addr) >> 12) & 0x3ff)
#define PTE_ADDR_MASK         0xfffff000

typedef struct brk
{
    uint32_t addr;  // the address that the debugger gave
    uint32_t phys;  // physical address of the word
    uint32_t saved; // the instruction under the word
    uint32_t kinds; // `BREAK_` bits; 0 for a free entry
} brk_t;

static brk_t breaks[BREAKS_MAX];
static bool is_planted; // the words are in memory

char exec_name[EXEC_NAME_SIZE];

// The server's code and the way into it, which `sys/debug/kernel.ld` puts together
extern char _gdb_text[];
extern char _gdb_etext[];

/* Memory */

bool is_server_code(uint32_t addr)
{
    return addr >= (uint32_t) _gdb_text && addr < (uint32_t) _gdb_etext;
}

/*
    The physical address of the byte at `addr`: the kernel's addresses are
    physical ones from `KERN_BASE`, and the lower ones go through the page
    tables of the current process. The scheduler has no process, and the
    tables in `cr3` may then be freed ones. Nothing is added to the tables:
    a stack page that the program has not touched yet is not there.
*/
static bool translate(uint32_t addr, uint32_t *phys)
{
    if (addr >= KERN_BASE) {
        *phys = addr - KERN_BASE;
        return true;
    }
    if (current_proc == NULL) {
        return false;
    }

    uint32_t top = current_proc->page_dir[PT_TOP_INDEX(addr)];
    if (!(top & PTE_P)) {
        return false;
    }
    uint32_t *table = PHYS_TO_KERN(top & PTE_ADDR_MASK);
    uint32_t entry = table[PT_SECOND_INDEX(addr)];
    if (!(entry & PTE_P) || !(entry & PTE_U)) {
        return false;
    }
    *phys = (entry & PTE_ADDR_MASK) | (addr & (PAGE_SIZE - 1));
    return true;
}

// RAM may be read and written, the boot ROM only read, and a device's registers neither
static bool is_memory(uint32_t phys, bool is_write)
{
    if (phys < get_ram_size()) {
        return true;
    }
    return !is_write && phys >= ROM_BASE && phys < ROM_BASE + ROM_SIZE;
}

bool gdb_read_word(uint32_t addr, uint32_t *word)
{
    uint32_t phys;
    if ((addr & 3) != 0 || !translate(addr, &phys) || !is_memory(phys, false)) {
        return false;
    }
    *word = *(uint32_t *) PHYS_TO_KERN(phys);
    return true;
}

bool gdb_read_mem(uint32_t addr, uint32_t size, uint8_t *bytes)
{
    for (uint32_t i = 0; i < size; ++i) {
        uint32_t phys;
        if (!translate(addr + i, &phys) || !is_memory(phys, false)) {
            return false;
        }
        bytes[i] = *(uint8_t *) PHYS_TO_KERN(phys);
    }
    return true;
}

// A write that reaches the boot ROM or a device is refused whole
bool gdb_write_mem(uint32_t addr, uint32_t size, const uint8_t *bytes)
{
    uint32_t phys;
    for (uint32_t i = 0; i < size; ++i) {
        if (!translate(addr + i, &phys) || !is_memory(phys, true)) {
            return false;
        }
    }
    for (uint32_t i = 0; i < size; ++i) {
        translate(addr + i, &phys);
        *(uint8_t *) PHYS_TO_KERN(phys) = bytes[i];
    }
    return true;
}

/* Breakpoints */

static brk_t *find_break(uint32_t phys)
{
    for (uint32_t i = 0; i < BREAKS_MAX; ++i) {
        if (breaks[i].kinds != 0 && breaks[i].phys == phys) {
            return &breaks[i];
        }
    }
    return NULL;
}

// Adds a kind of breakpoint at the word at `phys`, written at once while the kernel runs
static bool add_break(uint32_t addr, uint32_t phys, uint32_t kind)
{
    brk_t *brk = find_break(phys);
    if (brk == NULL) {
        for (uint32_t i = 0; i < BREAKS_MAX && brk == NULL; ++i) {
            if (breaks[i].kinds == 0) {
                brk = &breaks[i];
            }
        }
        if (brk == NULL) {
            return false;
        }
        uint32_t *word = PHYS_TO_KERN(phys);
        brk->phys = phys;
        brk->saved = *word;
        if (is_planted) {
            *word = GDB_BREAK_WORD;
        }
    }
    brk->addr = addr;
    brk->kinds |= kind;
    return true;
}

// Takes a kind away from a breakpoint; the last kind frees it and puts the instruction back
static void remove_kind(brk_t *brk, uint32_t kind)
{
    brk->kinds &= ~kind;
    if (brk->kinds == 0 && is_planted) {
        *(uint32_t *) PHYS_TO_KERN(brk->phys) = brk->saved;
    }
}

bool set_break(uint32_t addr, uint32_t kind)
{
    uint32_t phys;
    if ((addr & 3) != 0 || is_server_code(addr) || !translate(addr, &phys) || !is_memory(phys, true)) {
        return false;
    }
    return add_break(addr, phys, kind);
}

/*
    A debugger takes its breakpoints away by the addresses that it gave, at
    every stop, so the address finds the entry even when another process
    runs now.
*/
void clear_break(uint32_t addr, uint32_t kind)
{
    for (uint32_t i = 0; i < BREAKS_MAX; ++i) {
        if ((breaks[i].kinds & kind) && breaks[i].addr == addr) {
            remove_kind(&breaks[i], kind);
        }
    }
}

/*
    The instruction is read again at every resume: a debugger may have
    written memory under a breakpoint while the kernel was stopped.
*/
void plant_breaks(void)
{
    for (uint32_t i = 0; i < BREAKS_MAX; ++i) {
        if (breaks[i].kinds != 0) {
            uint32_t *word = PHYS_TO_KERN(breaks[i].phys);
            breaks[i].saved = *word;
            *word = GDB_BREAK_WORD;
        }
    }
    is_planted = true;
}

void lift_breaks(void)
{
    if (!is_planted) {
        return;
    }
    for (uint32_t i = 0; i < BREAKS_MAX; ++i) {
        if (breaks[i].kinds != 0) {
            *(uint32_t *) PHYS_TO_KERN(breaks[i].phys) = breaks[i].saved;
        }
    }
    is_planted = false;
}

uint32_t take_break(uint32_t ip, uint32_t kinds)
{
    uint32_t phys;
    if (!translate(ip, &phys)) {
        return 0;
    }
    brk_t *brk = find_break(phys);
    if (brk == NULL) {
        return 0;
    }
    uint32_t found = brk->kinds;
    remove_kind(brk, kinds);
    return found;
}

void clear_breaks(void)
{
    lift_breaks();
    for (uint32_t i = 0; i < BREAKS_MAX; ++i) {
        breaks[i].kinds = 0;
    }
    exec_name[0] = '\0';
}

/* The Kernel's Calls */

void gdb_page_freed(const void *page)
{
    uint32_t phys = KERN_TO_PHYS(page);
    for (uint32_t i = 0; i < BREAKS_MAX; ++i) {
        if (breaks[i].kinds != 0 && breaks[i].phys - phys < PAGE_SIZE) {
            breaks[i].kinds = 0; // the page's bytes are no longer anybody's
        }
    }
}

void gdb_page_copied(const void *page, void *copy)
{
    uint32_t phys = KERN_TO_PHYS(page);
    if (!is_planted) {
        return;
    }
    for (uint32_t i = 0; i < BREAKS_MAX; ++i) {
        uint32_t offset = breaks[i].phys - phys;
        if (breaks[i].kinds != 0 && offset < PAGE_SIZE) {
            *(uint32_t *) ((uint8_t *) copy + offset) = breaks[i].saved;
        }
    }
}

/*
    The kernel calls this when it has read a program into new pages and
    before the program runs. The name is the file's on the disk. The server
    forgets the name when the program stops at its entry.
*/
void gdb_program_loaded(const char *name, uint32_t *page_dir, uint32_t entry)
{
    uint32_t i = 0;
    while (exec_name[i] != '\0' && exec_name[i] == name[i]) {
        ++i;
    }
    if (exec_name[0] == '\0' || exec_name[i] != name[i]) {
        return;
    }

    uint32_t top = page_dir[PT_TOP_INDEX(entry)];
    if (!(top & PTE_P)) {
        return;
    }
    uint32_t pte = ((uint32_t *) PHYS_TO_KERN(top & PTE_ADDR_MASK))[PT_SECOND_INDEX(entry)];
    if (!(pte & PTE_P) || (entry & 3) != 0) {
        return;
    }
    add_break(entry, (pte & PTE_ADDR_MASK) | (entry & (PAGE_SIZE - 1)), BREAK_EXEC);
}
