/*
    The debug server of the kernel: GDB's remote serial protocol on the
    console, as kgdb is for Linux. A kernel built with `GDB_SERVER=1` has it
    (`Readme.md` says how); the other kernels have none of these functions.
*/

#ifndef _GDB_H_
#define _GDB_H_

#include <stdbool.h>

#include "sys/isr.h"
#include "sys/lib/kint.h"

/* The Kernel's Calls */

/*
    Takes the exception of an invalid instruction, which a breakpoint raises,
    and stops in the server until a debugger has connected and continues.
*/
void init_gdb(void);

// Whether a debugger holds the console
bool gdb_is_attached(void);

// Prints a byte for the debugger, in a packet of its own, while it holds the console
void gdb_putc(char ch);

// Takes the console's bytes while a debugger holds it: Ctrl-C stops the kernel
void gdb_console_irq(isr_params_t *params);

// Forgets the breakpoints of a page that has gone back to the free pages
void gdb_page_freed(const void *page);

// Puts back, in a copy of a page, the instructions under the page's breakpoints
void gdb_page_copied(const void *page, void *copy);

// Stops at the first instruction of a program that `monitor exec NAME` waits for
void gdb_program_loaded(const char *name, uint32_t *page_dir, uint32_t entry);

/* Inside the Server */

#define GDB_BREAK_WORD 0x000000ff // a word that the CPU does not know: exception 0

// The registers that GDB numbers 0 to 12 (`asc2-tools/gdbstub/debug-interface.md`)
#define GDB_REG_SP    9
#define GDB_REG_LR    10
#define GDB_REG_IP    11
#define GDB_REG_FLAGS 12

// The breakpoint word, in a function of its own: `gdb_break()` stops in the server
void gdb_break(void);

// The control registers that the trap record does not hold, as they are now
uint32_t read_cr3(void);
uint32_t read_cr7(void);
uint32_t read_cr8(void);

// A register of the stopped code, by GDB's number from 0 to 12
uint32_t get_frame_reg(const isr_params_t *params, uint32_t reg);
void set_frame_reg(isr_params_t *params, uint32_t reg, uint32_t value);

/*
    Memory as the stopped code sees it: the kernel's addresses from
    `KERN_BASE`, and below them those of the current process. Each returns
    false and changes nothing for an address that is not in RAM or, for a
    read, the boot ROM.
*/
bool gdb_read_word(uint32_t addr, uint32_t *word);
bool gdb_read_mem(uint32_t addr, uint32_t size, uint8_t *bytes);
bool gdb_write_mem(uint32_t addr, uint32_t size, const uint8_t *bytes);

// Whether `addr` is code that a breakpoint may not stop: the server and the way into it
bool is_server_code(uint32_t addr);

// The kinds of breakpoint, as bits: one word may be under several
#define BREAK_SET  0b001 // set by the debugger (`Z0`)
#define BREAK_STEP 0b010 // the end of a step
#define BREAK_EXEC 0b100 // the start of a program that `monitor exec` waits for

// Sets or clears a breakpoint of a kind at an address; false if it cannot be set
bool set_break(uint32_t addr, uint32_t kind);
void clear_break(uint32_t addr, uint32_t kind);

// Writes the breakpoint words into memory, or puts the instructions back
void plant_breaks(void);
void lift_breaks(void);

// The kinds of breakpoint at the word where `ip` stopped, and clears those of `kinds` there
uint32_t take_break(uint32_t ip, uint32_t kinds);

// Forgets every breakpoint, as a debugger that detaches leaves none
void clear_breaks(void);

// The program that `monitor exec` waits for, or "" for none
#define EXEC_NAME_SIZE 32 // bytes of the name, with its zero
extern char exec_name[EXEC_NAME_SIZE];

// Steps one instruction: 1 when it is done in the frame, 0 when it will run, -1 when it cannot
int32_t start_step(isr_params_t *params);

// Ends a step at a stop: gives the frame the interrupt flag that it is to have
void end_step(isr_params_t *params);

#endif
