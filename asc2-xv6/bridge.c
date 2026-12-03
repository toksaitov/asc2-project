// The bridge's console and the interrupt line of its devices.
//
// The interrupt line is a level: it is high while a device that is
// allowed to interrupt has something to say. The status register tells
// which devices these are. The console drops its request when its last
// typed byte is taken, the disk when ideintr tells it so.
//
// The bridge keeps the typed bytes that the kernel has not taken. The
// console may interrupt only while a process waits for a line
// (bridgelisten), so what is typed at other times waits there, and
// not in the small buffer of console.c.

#include "types.h"
#include "defs.h"
#include "param.h"
#include "traps.h"
#include "memlayout.h"
#include "bridge.h"

void
bridgeinit(void)
{
  // No device may interrupt yet. The disk adds its bit in ideinit,
  // the console when the first process reads from it.
  RPREG(RP_IRQ_ENABLE_ADDR) = 0;
  picenable(IRQ_BRIDGE);
}

// Let typed bytes interrupt, or keep them waiting in the bridge.
// The disk's bit of the register stays as it is.
void
bridgelisten(int on)
{
  if(on)
    RPREG(RP_IRQ_ENABLE_ADDR) = RPREG(RP_IRQ_ENABLE_ADDR) | RP_IRQ_FLAG_CON;
  else
    RPREG(RP_IRQ_ENABLE_ADDR) = RPREG(RP_IRQ_ENABLE_ADDR) & ~RP_IRQ_FLAG_CON;
}

void
bridgeputc(int c)
{
  while(!(RPREG(RP_CON_STAT_ADDR) & RP_CON_FLAG_OUTPUT))
    ;
  RPREG(RP_CON_DATA_ADDR) = c;
}

static int
bridgegetc(void)
{
  uint c;

  c = RPREG(RP_CON_DATA_ADDR);
  if(c == RP_CON_NO_DATA)
    return -1;
  return c;
}

void
bridgeintr(void)
{
  uint stat;

  stat = RPREG(RP_IRQ_STAT_ADDR) & RPREG(RP_IRQ_ENABLE_ADDR);
  if(stat & RP_IRQ_FLAG_DISK)
    ideintr();
  if(stat & RP_IRQ_FLAG_CON)
    consoleintr(bridgegetc);
}
