// mkfs: make the image of a disk with a file system, on the computer
// that builds xv6. Its files are those named on the command line,
// all in the root directory.

#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <assert.h>
#include <sys/stat.h>

#define stat xv6_stat  // avoid clash with host struct stat
#include "types.h"
#include "fs.h"
#include "stat.h"
#include "param.h"

// Windows opens a file as text unless told otherwise, and its files have
// no mode bits for fchmod() to set.
#ifndef O_BINARY
#define O_BINARY 0
#endif

#ifndef static_assert
#define static_assert(a, b) do { switch (0) case 0: case (a): ; } while (0)
#endif

#define NINODES 200

// Disk layout:
// [ boot block | sb block | log | inode blocks | free bit map | data blocks ]

int nbitmap = FSSIZE/(BSIZE*8) + 1;
int ninodeblocks = NINODES / IPB + 1;
int nlog = LOGSIZE;
int nmeta;    // Number of meta blocks (boot, sb, nlog, inode, bitmap)
int nblocks;  // Number of data blocks

int fsfd;
char *tmpname; // the image while it is made, in the output's directory
struct superblock sb;
char zeroes[BSIZE];
uint freeinode = 1;
uint freeblock;


void balloc(int);
void wsect(uint, void*);
void winode(uint, struct dinode*);
void rinode(uint inum, struct dinode *ip);
void rsect(uint sec, void *buf);
uint ialloc(ushort type);
uint blockalloc(void);
void iappend(uint inum, void *p, int n);

// Remove the unfinished image when mkfs fails, so that the image
// that it would replace stays as it was.
void
removetmp(void)
{
  if(tmpname != 0)
    unlink(tmpname);
}

// The name of a file in the file system: the last part of its path,
// since the files come from the directories of the build, without
// a leading _. The binaries are named _rm, _cat, etc. to keep the
// build operating system from trying to execute them in place of
// system binaries like rm and cat.
char*
fsname(char *path)
{
  char *name;

  if((name = strrchr(path, '/')) != 0)
    name++;
  else
    name = path;
  if(name[0] == '_')
    name++;
  return name;
}

// convert to intel byte order
ushort
xshort(ushort x)
{
  ushort y;
  uchar *a = (uchar*)&y;
  a[0] = x;
  a[1] = x >> 8;
  return y;
}

uint
xint(uint x)
{
  uint y;
  uchar *a = (uchar*)&y;
  a[0] = x;
  a[1] = x >> 8;
  a[2] = x >> 16;
  a[3] = x >> 24;
  return y;
}

int
main(int argc, char *argv[])
{
  int i, j, cc, fd;
  uint rootino, inum, off, size;
  struct dirent de;
  char buf[BSIZE];
  struct dinode din;
  char *name, *slash;
  int dirlen;
#ifndef _WIN32
  mode_t mask;
#endif


  static_assert(sizeof(int) == 4, "Integers must be 4 bytes!");

  // The image is a disk of the bridge: a whole number of sectors.
  static_assert(FSSIZE % BPS == 0, "FSSIZE must be a multiple of BPS!");

  if(argc < 2){
    fprintf(stderr, "Usage: mkfs fs.img files...\n");
    exit(1);
  }

  assert((BSIZE % sizeof(struct dinode)) == 0);
  assert((BSIZE % sizeof(struct dirent)) == 0);

  // The image is made in a new file of its own in the directory of the
  // output, so that no input and no other run of mkfs has its name. The
  // name is short, so it fits wherever the output's fits. The file gets
  // the mode that open() with 0666 would give it.
  slash = strrchr(argv[1], '/');
  dirlen = slash == 0 ? 0 : slash - argv[1] + 1;
  tmpname = malloc(dirlen + sizeof("mkfs.XXXXXX"));
  if(tmpname == 0){
    perror("malloc");
    exit(1);
  }
  sprintf(tmpname, "%.*smkfs.XXXXXX", dirlen, argv[1]);
  fsfd = mkstemp(tmpname);
  if(fsfd < 0){
    perror(tmpname);
    exit(1);
  }
  atexit(removetmp);
#ifndef _WIN32
  mask = umask(0);
  umask(mask);
  if(fchmod(fsfd, 0666 & ~mask) < 0){
    perror(tmpname);
    exit(1);
  }
#endif

  nmeta = 2 + nlog + ninodeblocks + nbitmap;
  nblocks = FSSIZE - nmeta;

  sb.size = xint(FSSIZE);
  sb.nblocks = xint(nblocks);
  sb.ninodes = xint(NINODES);
  sb.nlog = xint(nlog);
  sb.logstart = xint(2);
  sb.inodestart = xint(2+nlog);
  sb.bmapstart = xint(2+nlog+ninodeblocks);

  printf("nmeta %d (boot, super, log blocks %u inode blocks %u, bitmap blocks %u) blocks %d total %d\n",
         nmeta, nlog, ninodeblocks, nbitmap, nblocks, FSSIZE);

  freeblock = nmeta;     // the first free block that we can allocate

  for(i = 0; i < FSSIZE; i++)
    wsect(i, zeroes);

  memset(buf, 0, sizeof(buf));
  memmove(buf, &sb, sizeof(sb));
  wsect(1, buf);

  rootino = ialloc(T_DIR);
  assert(rootino == ROOTINO);

  memset(&de, 0, sizeof(de));
  de.inum = xshort(rootino);
  strcpy(de.name, ".");
  iappend(rootino, &de, sizeof(de));

  memset(&de, 0, sizeof(de));
  de.inum = xshort(rootino);
  strcpy(de.name, "..");
  iappend(rootino, &de, sizeof(de));

  for(i = 2; i < argc; i++){
    if((fd = open(argv[i], O_RDONLY | O_BINARY)) < 0){
      perror(argv[i]);
      exit(1);
    }

    name = fsname(argv[i]);
    if(strlen(name) == 0 || strlen(name) > DIRSIZ){
      fprintf(stderr, "mkfs: %s: the name must have 1 to %d characters\n",
              argv[i], DIRSIZ);
      exit(1);
    }
    if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0){
      fprintf(stderr, "mkfs: %s: the root has the name %s already\n",
              argv[i], name);
      exit(1);
    }
    for(j = 2; j < i; j++){
      if(strcmp(fsname(argv[j]), name) == 0){
        fprintf(stderr, "mkfs: %s and %s: two files have the name %s\n",
                argv[j], argv[i], name);
        exit(1);
      }
    }

    inum = ialloc(T_FILE);

    memset(&de, 0, sizeof(de));
    de.inum = xshort(inum);
    strncpy(de.name, name, DIRSIZ);
    iappend(rootino, &de, sizeof(de));

    size = 0;
    while((cc = read(fd, buf, sizeof(buf))) > 0){
      size += cc;
      if(size > MAXFILE * BSIZE){
        fprintf(stderr, "mkfs: %s: larger than the largest file, %d bytes\n",
                argv[i], (int)(MAXFILE * BSIZE));
        exit(1);
      }
      iappend(inum, buf, cc);
    }
    if(cc < 0){
      perror(argv[i]);
      exit(1);
    }

    close(fd);
  }

  // fix size of root inode dir: the whole of its last block, whose
  // unused entries are zeros
  rinode(rootino, &din);
  off = xint(din.size);
  off = ((off + BSIZE - 1) / BSIZE) * BSIZE;
  din.size = xint(off);
  winode(rootino, &din);

  balloc(freeblock);

  // rename() on Windows does not replace a file that is there already
#ifdef _WIN32
  remove(argv[1]);
#endif
  if(close(fsfd) < 0 || rename(tmpname, argv[1]) < 0){
    perror(argv[1]);
    exit(1);
  }
  tmpname = 0;
  exit(0);
}

void
wsect(uint sec, void *buf)
{
  if(lseek(fsfd, sec * BSIZE, 0) != sec * BSIZE){
    perror("lseek");
    exit(1);
  }
  if(write(fsfd, buf, BSIZE) != BSIZE){
    perror("write");
    exit(1);
  }
}

void
winode(uint inum, struct dinode *ip)
{
  char buf[BSIZE];
  uint bn;
  struct dinode *dip;

  bn = IBLOCK(inum, sb);
  rsect(bn, buf);
  dip = ((struct dinode*)buf) + (inum % IPB);
  *dip = *ip;
  wsect(bn, buf);
}

void
rinode(uint inum, struct dinode *ip)
{
  char buf[BSIZE];
  uint bn;
  struct dinode *dip;

  bn = IBLOCK(inum, sb);
  rsect(bn, buf);
  dip = ((struct dinode*)buf) + (inum % IPB);
  *ip = *dip;
}

void
rsect(uint sec, void *buf)
{
  if(lseek(fsfd, sec * BSIZE, 0) != sec * BSIZE){
    perror("lseek");
    exit(1);
  }
  if(read(fsfd, buf, BSIZE) != BSIZE){
    perror("read");
    exit(1);
  }
}

uint
ialloc(ushort type)
{
  uint inum = freeinode++;
  struct dinode din;

  if(inum >= NINODES){
    fprintf(stderr, "mkfs: more files than the %d inodes hold\n", NINODES);
    exit(1);
  }

  memset(&din, 0, sizeof(din));
  din.type = xshort(type);
  din.nlink = xshort(1);
  din.size = xint(0);
  winode(inum, &din);
  return inum;
}

// Take the next free block.
uint
blockalloc(void)
{
  if(freeblock >= FSSIZE){
    fprintf(stderr, "mkfs: the files do not fit in %d blocks\n", FSSIZE);
    exit(1);
  }
  return freeblock++;
}

void
balloc(int used)
{
  uchar buf[BSIZE];
  int i;

  printf("balloc: first %d blocks have been allocated\n", used);
  assert(used < BSIZE*8);
  memset(buf, 0, BSIZE);
  for(i = 0; i < used; i++){
    buf[i/8] = buf[i/8] | (0x1 << (i%8));
  }
  printf("balloc: write bitmap block at sector %d\n", sb.bmapstart);
  wsect(sb.bmapstart, buf);
}

#define min(a, b) ((a) < (b) ? (a) : (b))

void
iappend(uint inum, void *xp, int n)
{
  char *p = (char*)xp;
  uint fbn, off, n1;
  struct dinode din;
  char buf[BSIZE];
  uint indirect[NINDIRECT];
  uint x;

  rinode(inum, &din);
  off = xint(din.size);
  // printf("append inum %d at off %d sz %d\n", inum, off, n);
  while(n > 0){
    fbn = off / BSIZE;
    assert(fbn < MAXFILE);
    if(fbn < NDIRECT){
      if(xint(din.addrs[fbn]) == 0){
        din.addrs[fbn] = xint(blockalloc());
      }
      x = xint(din.addrs[fbn]);
    } else {
      if(xint(din.addrs[NDIRECT]) == 0){
        din.addrs[NDIRECT] = xint(blockalloc());
      }
      rsect(xint(din.addrs[NDIRECT]), (char*)indirect);
      if(indirect[fbn - NDIRECT] == 0){
        indirect[fbn - NDIRECT] = xint(blockalloc());
        wsect(xint(din.addrs[NDIRECT]), (char*)indirect);
      }
      x = xint(indirect[fbn-NDIRECT]);
    }
    n1 = min(n, (fbn + 1) * BSIZE - off);
    rsect(x, buf);
    memmove(buf + off - (fbn * BSIZE), p, n1);
    wsect(x, buf);
    n -= n1;
    off += n1;
    p += n1;
  }
  din.size = xint(off);
  winode(inum, &din);
}
