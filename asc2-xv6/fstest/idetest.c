// idetest: the disk driver alone on the bare machine, with no kernel
// around it. The functions of the kernel that ide.c calls are the few
// below. There are no interrupts and no processes here: sleep, which
// the driver calls to wait for a request, asks the driver whether the
// disk has finished, as the interrupt of the disk would.
//
// The test swaps the two halves of the file system block by block,
// and the computer that runs it compares the disk that is left with
// the image whose halves it has swapped itself. A block and the one
// it is swapped with lie at different places of their sectors, so a
// block that the driver takes from a wrong place or puts at one does
// not come out right. The requests go to the driver four at a time:
// two writes to one sector wait in its queue one behind the other.

#include "types.h"
#include "defs.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "buf.h"
#include "out.h"

#define HALF (FSSIZE / 2)
#define NREQ 4 // requests of a round

#if FSSIZE % 4 != 0 || HALF % BPS == 0
#error "the halves of the file system do not suit the test"
#endif

void halt(void);

static struct buf bufs[NREQ];
static int nqueued; // requests of the round that the driver has

void
initlock(struct spinlock *lk, char *name)
{
}

void
acquire(struct spinlock *lk)
{
}

void
release(struct spinlock *lk)
{
}

int
holdingsleep(struct sleeplock *lk)
{
  return 1;
}

void
wakeup(void *chan)
{
}

void*
memmove(void *dst, const void *src, uint n)
{
  const char *s;
  char *d;

  s = src;
  d = dst;
  while(n-- > 0)
    *d++ = *s++;
  return dst;
}

void
panic(char *s)
{
  put_str("panic: ");
  put_str(s);
  put_char('\n');
  halt();
}

// iderw has put its request in the queue and waits for it. Give the
// driver the next request of the round, so that all of them wait in
// the queue together; then ask about the disk.
void
sleep(void *chan, struct spinlock *lk)
{
  if(nqueued < NREQ)
    iderw(&bufs[nqueued++]);
  else
    ideintr();
}

// Run the requests of a round: iderw returns when the first one has
// finished, and by then the others must have finished too.
static void
runround(void)
{
  int i;

  nqueued = 1;
  iderw(&bufs[0]);
  for(i = 0; i < NREQ; i++)
    if((bufs[i].flags & (B_VALID|B_DIRTY)) != B_VALID)
      panic("idetest: a request has not finished");
}

int
main(void)
{
  uint b;
  int i;

  ideinit();

  for(b = 0; b < HALF; b += 2){
    // Read two blocks of the first half and their two of the second.
    for(i = 0; i < NREQ; i++){
      bufs[i].dev = ROOTDEV;
      bufs[i].flags = 0;
    }
    bufs[0].blockno = b;
    bufs[1].blockno = b + 1;
    bufs[2].blockno = b + HALF;
    bufs[3].blockno = b + HALF + 1;
    runround();

    // Write each block where the other one was.
    for(i = 0; i < NREQ; i++)
      bufs[i].flags |= B_DIRTY;
    bufs[0].blockno = b + HALF;
    bufs[1].blockno = b + HALF + 1;
    bufs[2].blockno = b;
    bufs[3].blockno = b + 1;
    runround();
  }

  put_str("idetest: the halves of the disk are swapped\n");
  return 0;
}
