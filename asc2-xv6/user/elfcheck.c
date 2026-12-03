// elfcheck: read the programs that the linker has made, on the
// computer that builds xv6, and ask of each what the kernel will ask
// before it runs it. exec() of exec.c follows the ELF header and the
// program headers and refuses a file with a fault in them, or with an
// entry that is not one of the instructions it loads. Two more rules
// are not exec's: the file is for Alm, and mkfs refuses a file larger
// than the largest file of the disk. It takes the paths of the
// programs and says which rule a file breaks.

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>

#include "types.h"
#include "param.h"
#include "fs.h"
#include "memlayout.h"
#include "mmu.h"
#include "elf.h"

#define ELF_MACHINE 0xa5c2 // Alm, as the assembler and the compiler write it

uchar file[MAXFILE*BSIZE+1];
char *name;

void
fail(char *fmt, ...)
{
  va_list ap;

  fprintf(stderr, "elfcheck: %s: ", name);
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fprintf(stderr, "\n");
  exit(1);
}

// The numbers of an ELF file for Alm are in intel byte order.
uint
getshort(uchar *p)
{
  return p[0] | p[1] << 8;
}

uint
getint(uchar *p)
{
  return p[0] | p[1] << 8 | p[2] << 16 | (uint)p[3] << 24;
}

#define EHDR(field) (file + offsetof(struct elfhdr, field))
#define PHDR(field) (file + off + offsetof(struct proghdr, field))

int
main(int argc, char *argv[])
{
  uint i, size, entry, phoff, phnum, off, sz, started;
  uint type, fileoff, vaddr, filesz, memsz, flags;
  char *last;
  FILE *f;
  int a;

  if(argc < 2){
    fprintf(stderr, "Usage: elfcheck programs...\n");
    exit(1);
  }

  for(a = 1; a < argc; a++){
    name = argv[a];
    if((f = fopen(name, "rb")) == 0){
      perror(name);
      exit(1);
    }
    size = fread(file, 1, sizeof(file), f);
    fclose(f);

    // mkfs: the file has the blocks that one inode can name.
    if(size > MAXFILE*BSIZE)
      fail("larger than the largest file of the disk, %u bytes", MAXFILE*BSIZE);

    // exec: the ELF header.
    if(size < sizeof(struct elfhdr))
      fail("shorter than an ELF header");
    if(getint(EHDR(magic)) != ELF_MAGIC)
      fail("not an ELF file");
    if(getshort(EHDR(machine)) != ELF_MACHINE)
      fail("not a program for Alm");
    entry = getint(EHDR(entry));
    phoff = getint(EHDR(phoff));
    phnum = getshort(EHDR(phnum));

    // exec: the parts of the program that it loads. sz is the end of
    // the process, as in exec.
    sz = USERBASE;
    started = 0;
    for(i = 0, off = phoff; i < phnum; i++, off += sizeof(struct proghdr)){
      if(off > size || off + sizeof(struct proghdr) < off ||
         off + sizeof(struct proghdr) > size)
        fail("program header %u is outside the file", i);
      type = getint(PHDR(type));
      fileoff = getint(PHDR(off));
      vaddr = getint(PHDR(vaddr));
      filesz = getint(PHDR(filesz));
      memsz = getint(PHDR(memsz));
      flags = getint(PHDR(flags));
      if(type != ELF_PROG_LOAD)
        continue;
      if(memsz < filesz)
        fail("part %u is longer in the file than in memory", i);
      if(vaddr + memsz < vaddr)
        fail("part %u runs past the last address", i);
      if(vaddr < USERBASE)
        fail("part %u is at 0x%x, below USERBASE", i, vaddr);
      // allocuvm: a process ends below the kernel.
      if(vaddr + memsz >= KERNBASE)
        fail("part %u reaches KERNBASE", i);
      if(vaddr + memsz > sz)
        sz = vaddr + memsz;
      // loaduvm: readi must find every byte of the part.
      if(fileoff > size || filesz > size - fileoff)
        fail("part %u is outside the file", i);
      // exec: the four bytes of the entry are in a part that it loads.
      if((flags & ELF_PROG_FLAG_EXEC) && entry >= vaddr &&
         filesz >= 4 && entry - vaddr <= filesz - 4)
        started = 1;
    }

    // exec: the guard page and the page of the stack.
    sz = PGROUNDUP(sz);
    if(sz + 2*PGSIZE >= KERNBASE)
      fail("no room for the stack below KERNBASE");
    sz += 2*PGSIZE;

    // exec: the entry is an instruction of a part that it loads.
    if(!started || entry % 4 != 0)
      fail("the entry 0x%x is not an instruction of the program", entry);

    last = strrchr(name, '/');
    printf("passed: user/%s (%u bytes, %u pages)\n",
           last ? last + 1 : name, size, (sz - USERBASE) / PGSIZE);
  }
  exit(0);
}
