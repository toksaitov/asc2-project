// The timer of the chip.
//
// It has two IO ports. A byte written to the command port tells what the
// next byte written to the data port means: the high byte of the period,
// or the low byte. The write of the low byte starts a new period, and at
// the end of every period the timer interrupts on IRQ_TIMER.

#include "types.h"
#include "defs.h"
#include "traps.h"
#include "alm.h"

// I/O Addresses of the timer
#define IO_TIMER_DATA   0x040
#define IO_TIMER_CMD    0x043

#define TIMER_SET_HIGH  0 // the next byte is the high byte of the period
#define TIMER_SET_LOW   1 // the next byte is the low byte of the period

// Steps of the timer between two interrupts: the longest period that
// the timer has. A step is 256 clocks of the chip; the emulator, which
// has no clock, makes one step per instruction. A tick costs the kernel
// about 5000 instructions, most of them in the locks and in the two
// walks over the process table, so a shorter period gives the programs
// less of the machine: at 0x2000 steps they had about half of it.
#define TIMER_PERIOD    0xFFFF

void
timerinit(void)
{
  outb(IO_TIMER_CMD, TIMER_SET_HIGH);
  outb(IO_TIMER_DATA, TIMER_PERIOD >> 8);
  outb(IO_TIMER_CMD, TIMER_SET_LOW);
  outb(IO_TIMER_DATA, TIMER_PERIOD & 0xFF);
  picenable(IRQ_TIMER);
}
