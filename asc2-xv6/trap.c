#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "alm.h"
#include "traps.h"
#include "spinlock.h"

extern void alltraps(void); // in trapasm.s

struct spinlock tickslock;
uint ticks;

// The chip finds the handler of a trap in the interrupt vector table,
// which has a fixed place: 256 addresses at the start of physical
// memory. Every entry names alltraps, since the chip leaves the number
// of the vector in the cause, where trap() reads it.
void
tvinit(void)
{
  uint *vectors;
  int i;

  vectors = (uint*)P2V(0);
  for(i = 0; i < 256; i++)
    vectors[i] = (uint)alltraps;

  initlock(&tickslock, "time");
}

//PAGEBREAK: 41
void
trap(struct trapframe *tf)
{
  uint trapno;

  trapno = CAUSE_VEC(tf->cause);
  if(trapno == T_INT && CAUSE_INT(tf->cause) == T_SYSCALL){
    if(myproc()->killed)
      exit();
    myproc()->tf = tf;
    // The chip enters every trap with interrupts off. A system call
    // may take long, so devices may interrupt it, as the trap gate
    // of the x86 lets them.
    sti();
    syscall();
    if(myproc()->killed)
      exit();
    return;
  }

  // An interrupt between the sti and the hlt of idle() must not
  // return to the hlt: the chip would sleep on a wakeup that this
  // interrupt brings.
  if(tf->ip == (uint)idlehlt)
    tf->ip += 4;

  switch(trapno){
  case T_IRQ0 + IRQ_TIMER:
    acquire(&tickslock);
    ticks++;
    wakeup(&ticks);
    release(&tickslock);
    break;
  case T_IRQ0 + IRQ_BRIDGE:
    // The disk and the console; bridgeintr() tells them apart.
    bridgeintr();
    break;

  //PAGEBREAK: 13
  default:
    if(myproc() == 0 || (tf->flags&FL_U) == 0){
      // In kernel, it must be our mistake.
      cprintf("unexpected trap %d cause 0x%x ip %x (addr=0x%x)\n",
              trapno, tf->cause, tf->ip, tf->addr);
      panic("trap");
    }
    // In user space, assume process misbehaved.
    cprintf("pid %d %s: trap %d cause 0x%x "
            "ip 0x%x addr 0x%x--kill proc\n",
            myproc()->pid, myproc()->name, trapno,
            tf->cause, tf->ip, tf->addr);
    myproc()->killed = 1;
  }

  // Force process exit if it has been killed and is in user space.
  // (If it is still executing in the kernel, let it keep running
  // until it gets to the regular system call return.)
  if(myproc() && myproc()->killed && (tf->flags&FL_U))
    exit();

  // Force process to give up CPU on clock tick.
  // If interrupts were on while locks held, would need to check nlock.
  if(myproc() && myproc()->state == RUNNING &&
     trapno == T_IRQ0+IRQ_TIMER)
    yield();

  // Check if the process has been killed since we yielded
  if(myproc() && myproc()->killed && (tf->flags&FL_U))
    exit();
}
