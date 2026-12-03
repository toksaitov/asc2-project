// The disk of the bridge, driven by DMA with the disk's interrupt.
//
// The bridge copies a whole sector of 4 KB between its disk and a
// buffer in RAM by itself. The driver writes the number of the sector,
// the physical address of the buffer and a command into three
// registers, and the end of the command raises the interrupt line of
// the bridge.
//
// A block of xv6 is 512 bytes, so eight blocks share a sector (fs.h).
// The driver has one buffer of a sector. To read a block it reads the
// block's sector and copies the block out of the buffer. To write a
// block it reads the sector, copies the block into the buffer and
// writes the sector back, so the seven other blocks return to the disk
// as they came.
//
// Each sector is checked from end to end by its sum, the sum of its
// words (idesum.s), since the CPU reads the buffer over the bus. Before
// a write the driver gives the bridge the sum of the buffer, and the
// bridge writes the sector only if its RAM has that sum. After a read
// the driver gives it the sum of what it has read, and the bridge
// compares it with the sum of the sector. A command whose sums differ
// is run again, IDETRIES times in all.

#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "buf.h"

// The registers of the disk and their bits, with the names and the
// values of asc2-emulated/asc.h, which explains each of them.
#define RP_IRQ_STAT_ADDR   0xFF0018
#define RP_IRQ_ENABLE_ADDR 0xFF001C
#define RP_DISK_SEC_ADDR   0xFF0020
#define RP_DISK_BUF_ADDR   0xFF0024
#define RP_DISK_CMD_ADDR   0xFF0028
#define RP_DISK_STAT_ADDR  0xFF002C
#define RP_DISK_SUM_ADDR   0xFF0080
#define RP_IRQ_FLAG_DISK   0b00000010
#define RP_DISK_SEC_SIZE   0x1000
#define RP_DISK_CMD_READ   1
#define RP_DISK_CMD_WRITE  2
#define RP_DISK_FLAG_BUSY  0b00000001
#define RP_DISK_FLAG_ERROR 0b00000010
#define RP_DISK_FLAG_SUM   0b00000100

// Times that a command is run while the sums of its sector differ.
#define IDETRIES 3

#if SECSIZE != RP_DISK_SEC_SIZE
#error "SECSIZE of fs.h is not the size of a sector of the bridge's disk"
#endif

// A register of the bridge is a word of memory at a physical address.
#define REG(addr) (*(volatile uint*)P2V(addr))

// idequeue points to the buf now being read/written to the disk.
// idequeue->qnext points to the next buf to be processed.
// You must hold idelock while manipulating queue.

static struct spinlock idelock;
static struct buf *idequeue;

// The sector of the block of idequeue. It is an array of words,
// since the bridge wants the address of a buffer to be a multiple
// of 4.
static uint sector[SECSIZE / sizeof(uint)];

// A write takes two commands. writing is set while the second one,
// which writes the changed sector back, is on the disk.
static int writing;

// Times that the command now on the disk has been started.
static int tries;

static int havedisk;
static void idestart(struct buf*);

// Wait for the disk to end its command. Until then the bridge
// ignores writes to the registers of the disk.
static void
idewait(void)
{
  while(REG(RP_DISK_STAT_ADDR) & RP_DISK_FLAG_BUSY)
    ;
}

// Start a command on the sector secno with the buffer sector. A
// write gives the bridge the sum of the buffer first.
static void
idecmd(uint cmd, uint secno)
{
  REG(RP_DISK_SEC_ADDR) = secno;
  REG(RP_DISK_BUF_ADDR) = V2P(sector);
  if(cmd == RP_DISK_CMD_WRITE)
    REG(RP_DISK_SUM_ADDR) = idesum(sector);
  REG(RP_DISK_CMD_ADDR) = cmd;
  tries++;
}

// The status of the command that has ended. A read that has ended
// without an error gives the bridge the sum of the buffer, and the
// bridge sets RP_DISK_FLAG_SUM if the sector had another sum.
static uint
idestat(int read)
{
  uint stat;

  stat = REG(RP_DISK_STAT_ADDR);
  if(read && !(stat & RP_DISK_FLAG_ERROR)){
    REG(RP_DISK_SUM_ADDR) = idesum(sector);
    stat = REG(RP_DISK_STAT_ADDR);
  }
  return stat;
}

void
ideinit(void)
{
  initlock(&idelock, "ide");
  idewait();

  // Check that there is a disk and that it holds the whole file
  // system: the bridge refuses a sector that the disk does not have.
  // Interrupts are still off, so wait for the answer in a loop.
  idecmd(RP_DISK_CMD_READ, FSSIZE / BPS - 1);
  idewait();
  havedisk = !(idestat(1) & RP_DISK_FLAG_ERROR);

  // The end of a command asks for an interrupt until 1 is written to
  // the disk's bit of the status register. The disk shares the line
  // with the console, whose bit of the enable register must stay as
  // it is.
  REG(RP_IRQ_STAT_ADDR) = RP_IRQ_FLAG_DISK;
  REG(RP_IRQ_ENABLE_ADDR) = REG(RP_IRQ_ENABLE_ADDR) | RP_IRQ_FLAG_DISK;
}

// Start the request for b.  Caller must hold idelock.
// A read and a write both begin by reading the sector of the block.
static void
idestart(struct buf *b)
{
  if(b == 0)
    panic("idestart");
  if(b->blockno >= FSSIZE)
    panic("incorrect blockno");

  writing = 0;
  tries = 0;
  idecmd(RP_DISK_CMD_READ, b->blockno / BPS);
}

// Interrupt handler. The line of the bridge is also the console's,
// so the handler of the line may call ideintr when the disk has
// nothing to report.
void
ideintr(void)
{
  struct buf *b;
  uchar *data;
  uint stat;

  // First queued buffer is the active request.
  acquire(&idelock);

  if(REG(RP_DISK_STAT_ADDR) & RP_DISK_FLAG_BUSY){
    release(&idelock);
    return;
  }
  REG(RP_IRQ_STAT_ADDR) = RP_IRQ_FLAG_DISK;

  if((b = idequeue) == 0){
    release(&idelock);
    return;
  }
  stat = idestat(!writing);
  if((stat & RP_DISK_FLAG_SUM) && tries < IDETRIES){
    idecmd(writing ? RP_DISK_CMD_WRITE : RP_DISK_CMD_READ, b->blockno / BPS);
    release(&idelock);
    return;
  }
  if(stat & (RP_DISK_FLAG_ERROR | RP_DISK_FLAG_SUM))
    panic("ideintr: disk error");

  // The block in the sector.
  data = (uchar*)sector + (b->blockno % BPS) * BSIZE;

  // A write has its sector now: change the block and write the
  // sector back. The request stays first in the queue, so no other
  // request starts before the sector is on the disk.
  if((b->flags & B_DIRTY) && !writing){
    memmove(data, b->data, BSIZE);
    writing = 1;
    tries = 0;
    idecmd(RP_DISK_CMD_WRITE, b->blockno / BPS);
    release(&idelock);
    return;
  }
  idequeue = b->qnext;

  // Read data if needed.
  if(!(b->flags & B_DIRTY))
    memmove(b->data, data, BSIZE);

  // Wake process waiting for this buf.
  b->flags |= B_VALID;
  b->flags &= ~B_DIRTY;
  wakeup(b);

  // Start disk on next buf in queue.
  if(idequeue != 0)
    idestart(idequeue);

  release(&idelock);
}

//PAGEBREAK!
// Sync buf with disk.
// If B_DIRTY is set, write buf to disk, clear B_DIRTY, set B_VALID.
// Else if B_VALID is not set, read buf from disk, set B_VALID.
void
iderw(struct buf *b)
{
  struct buf **pp;

  if(!holdingsleep(&b->lock))
    panic("iderw: buf not locked");
  if((b->flags & (B_VALID|B_DIRTY)) == B_VALID)
    panic("iderw: nothing to do");
  if(b->dev != ROOTDEV || !havedisk)
    panic("iderw: no such disk");

  acquire(&idelock);  //DOC:acquire-lock

  // Append b to idequeue.
  b->qnext = 0;
  for(pp=&idequeue; *pp; pp=&(*pp)->qnext)  //DOC:insert-queue
    ;
  *pp = b;

  // Start disk if necessary.
  if(idequeue == b)
    idestart(b);

  // Wait for request to finish.
  while((b->flags & (B_VALID|B_DIRTY)) != B_VALID){
    sleep(b, &idelock);
  }


  release(&idelock);
}
