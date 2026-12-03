// Mutual exclusion locks.
//
// The chip has one processor, so nothing spins here: the only code
// that could want a lock while another holds it is an interrupt
// handler, and a lock is held with interrupts off.

#include "types.h"
#include "defs.h"
#include "param.h"
#include "alm.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "spinlock.h"

void
initlock(struct spinlock *lk, char *name)
{
  lk->name = name;
  lk->locked = 0;
  lk->cpu = 0;
}

// Acquire the lock.
// Interrupts stay off until the matching release, so holding a lock
// for a long time keeps the devices waiting.
void
acquire(struct spinlock *lk)
{
  pushcli(); // disable interrupts to avoid deadlock.
  if(holding(lk))
    panic("acquire");

  // With interrupts off nothing else runs until the release. A lock
  // that is held here was taken by code that then gave up the
  // processor without releasing it, and would never be free.
  if(lk->locked)
    panic("acquire: lock is held");
  lk->locked = 1;

  // Record info about lock acquisition for debugging.
  lk->cpu = mycpu();
  getcallerpcs(&lk, lk->pcs);
}

// Release the lock.
void
release(struct spinlock *lk)
{
  if(!holding(lk))
    panic("release");

  lk->pcs[0] = 0;
  lk->cpu = 0;

  lk->locked = 0;

  popcli();
}

// Record the current call stack in pcs[] by following the fp chain.
// v is the address of the first argument of the function that asks:
// TinyCC's functions start with "push lr; push fp; mov sp fp", so the
// saved fp is two words below the first argument and the return
// address one.
void
getcallerpcs(void *v, uint pcs[])
{
  uint *fp;
  int i;

  fp = (uint*)v - 2;
  for(i = 0; i < 10; i++){
    if(fp == 0 || fp < (uint*)KERNBASE || fp == (uint*)0xffffffff)
      break;
    pcs[i] = fp[1];    // saved lr
    fp = (uint*)fp[0]; // saved fp
  }
  for(; i < 10; i++)
    pcs[i] = 0;
}

// Check whether this cpu is holding the lock.
int
holding(struct spinlock *lock)
{
  int r;
  pushcli();
  r = lock->locked && lock->cpu == mycpu();
  popcli();
  return r;
}


// Pushcli/popcli are like cli/sti except that they are matched:
// it takes two popcli to undo two pushcli.  Also, if interrupts
// are off, then pushcli, popcli leaves them off.

void
pushcli(void)
{
  int flags;

  flags = readflags();
  cli();
  if(mycpu()->ncli == 0)
    mycpu()->intena = flags & FL_I;
  mycpu()->ncli += 1;
}

void
popcli(void)
{
  if(readflags()&FL_I)
    panic("popcli - interruptible");
  if(--mycpu()->ncli < 0)
    panic("popcli");
  if(mycpu()->ncli == 0 && mycpu()->intena)
    sti();
}

