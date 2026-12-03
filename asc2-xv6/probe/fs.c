// A file system of two files, for the proof of the kernel with no disk.
//
// The probe kernel links this file in place of fs.c, log.c, bio.c and
// ide.c. Everything above them is the kernel as it is: the system
// calls, the file table, exec. The two files are "init", the probe
// program, an ELF file that image.s keeps in the image of the kernel,
// and "console", the device that mknod would make. Nothing can be
// made, removed or written but the console.

#include "types.h"
#include "defs.h"
#include "param.h"
#include "stat.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "file.h"

extern char probeinit[], probeinitend[]; // in image.s

static struct inode root = { .inum = 1, .type = T_DIR, .nlink = 1 };
static struct inode cons = { .inum = 2, .type = T_DEV, .major = CONSOLE, .nlink = 1 };
static struct inode init = { .inum = 3, .type = T_FILE, .nlink = 1 };

// The disk, the buffer cache and the log: there are none.

void
ideinit(void)
{
}

void
ideintr(void)
{
}

void
binit(void)
{
}

void
initlog(int dev)
{
}

void
begin_op(void)
{
}

void
end_op(void)
{
}

// The inodes: three that are always in memory.

void
iinit(int dev)
{
  init.size = probeinitend - probeinit;
}

struct inode*
idup(struct inode *ip)
{
  return ip;
}

void
ilock(struct inode *ip)
{
}

void
iunlock(struct inode *ip)
{
}

void
iput(struct inode *ip)
{
}

void
iunlockput(struct inode *ip)
{
}

void
iupdate(struct inode *ip)
{
}

struct inode*
ialloc(uint dev, short type)
{
  return 0;
}

void
stati(struct inode *ip, struct stat *st)
{
  st->dev = ip->dev;
  st->ino = ip->inum;
  st->type = ip->type;
  st->nlink = ip->nlink;
  st->size = ip->size;
}

int
readi(struct inode *ip, char *dst, uint off, uint n)
{
  if(ip->type == T_DEV){
    if(ip->major < 0 || ip->major >= NDEV || !devsw[ip->major].read)
      return -1;
    return devsw[ip->major].read(ip, dst, n);
  }

  if(ip != &init || off > ip->size || off + n < off)
    return -1;
  if(off + n > ip->size)
    n = ip->size - off;
  memmove(dst, probeinit + off, n);
  return n;
}

int
writei(struct inode *ip, char *src, uint off, uint n)
{
  if(ip->type == T_DEV){
    if(ip->major < 0 || ip->major >= NDEV || !devsw[ip->major].write)
      return -1;
    return devsw[ip->major].write(ip, src, n);
  }
  return -1;
}

// The directory: one, with the two names.

int
namecmp(const char *s, const char *t)
{
  return strncmp(s, t, DIRSIZ);
}

struct inode*
dirlookup(struct inode *dp, char *name, uint *poff)
{
  return 0;
}

int
dirlink(struct inode *dp, char *name, uint inum)
{
  return -1;
}

struct inode*
namei(char *path)
{
  while(*path == '/')
    path++;
  if(*path == 0)
    return &root;
  if(namecmp(path, "init") == 0)
    return &init;
  if(namecmp(path, "console") == 0)
    return &cons;
  return 0;
}

struct inode*
nameiparent(char *path, char *name)
{
  return 0;
}
