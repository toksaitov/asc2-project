// The interrupt controller of the chip.
//
// It has two IO ports. A byte written to the command port tells what the
// next byte written to the data port means: the mask, or the vector of
// line 0. A read of the data port gives the mask; a line whose bit is 1
// in it does not interrupt.
//
// The controller forgets a request when the chip takes it, so a handler
// has nothing to acknowledge at its end.

#include "types.h"
#include "alm.h"
#include "traps.h"

// I/O Addresses of the interrupt controller
#define IO_PIC_CMD      0x20 // what the next byte for the data port means
#define IO_PIC_DATA     0x21

#define PIC_SET_MASK    0 // the mask
#define PIC_SET_VEC     1 // the vector of line 0

void
picenable(int irq)
{
  uchar mask;

  mask = inb(IO_PIC_DATA);
  outb(IO_PIC_CMD, PIC_SET_MASK);
  outb(IO_PIC_DATA, mask & ~(1 << irq));
}

// Line n interrupts through the vector T_IRQ0 + n; no line may yet.
void
picinit(void)
{
  outb(IO_PIC_CMD, PIC_SET_VEC);
  outb(IO_PIC_DATA, T_IRQ0);
  outb(IO_PIC_CMD, PIC_SET_MASK);
  outb(IO_PIC_DATA, 0xFF);
}
