// Physical memory allocator, intended to allocate
// memory for user processes, kernel stacks, page table pages,
// and pipe buffers. Allocates 4096-byte pages.

#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "spinlock.h"

void freerange(void *vstart, void *vend);
extern char _end[]; // first address after the kernel's variables,
                    // defined by the linker

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  char *end; // first address after the last page of RAM
  struct run *freelist;
} kmem;

// main() calls kinit() with all the RAM that the bridge reports, from
// the end of the kernel's variables. The first page of RAM, with the
// trap vectors and the stack of main(), lies before them and is never
// given out.
void
kinit(void *vstart, void *vend)
{
  initlock(&kmem.lock, "kmem");
  kmem.end = vend;
  freerange(vstart, vend);
}

// Put the pages from vstart to vend on the free list. Only kinit()
// calls this, before anything can interrupt, so the lock is not
// taken. The pages have had no user yet and go on the list as they
// are: kfree() would fill each with junk first, which on 8 MB is
// eight million instructions before the first line on the console.
void
freerange(void *vstart, void *vend)
{
  char *p;
  struct run *r;

  p = (char*)PGROUNDUP((uint)vstart);
  for(; p + PGSIZE <= (char*)vend; p += PGSIZE){
    r = (struct run*)p;
    r->next = kmem.freelist;
    kmem.freelist = r;
  }
}
//PAGEBREAK: 21
// Free the page of physical memory pointed at by v,
// which should have been returned by a call to kalloc().
void
kfree(char *v)
{
  struct run *r;

  if((uint)v % PGSIZE || v < _end || v >= kmem.end)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(v, 1, PGSIZE);

  acquire(&kmem.lock);
  r = (struct run*)v;
  r->next = kmem.freelist;
  kmem.freelist = r;
  release(&kmem.lock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
char*
kalloc(void)
{
  struct run *r;

  acquire(&kmem.lock);
  r = kmem.freelist;
  if(r)
    kmem.freelist = r->next;
  release(&kmem.lock);
  return (char*)r;
}

