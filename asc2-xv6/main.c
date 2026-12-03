#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "alm.h"
#include "bridge.h"

extern char _end[]; // first address after the kernel's variables,
                    // defined by the linker

// The processor starts running C code here, from entry.s,
// on the stack in the page of the trap vectors.
int
main(void)
{
  kinit(_end, P2V(RPREG(RP_RAM_SIZE_ADDR))); // phys page allocator
  tvinit();        // trap vectors
  kvmalloc();      // kernel page table
  picinit();       // interrupt controller
  consoleinit();   // console hardware
  bridgeinit();    // console bytes and the bridge's interrupts
  pinit();         // process table
  binit();         // buffer cache
  fileinit();      // file table
  ideinit();       // disk
  timerinit();     // timer
  userinit();      // first user process
  cprintf("cpu%d: starting %d\n", cpuid(), cpuid());
  scheduler();     // start running processes
}
