// fscheck: read an image that mkfs has made back, on the computer that
// builds xv6, and compare it with the files it was made from: every
// file byte by byte through the block addresses of its inode, and
// every block of the image against the free bit map. It takes the
// arguments of mkfs and shares no code with it.

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define stat xv6_stat // avoid clash with host struct stat
#include "types.h"
#include "fs.h"
#include "stat.h"
#include "param.h"

#define NINODES 200 // as in mkfs.c

uchar img[FSSIZE*BSIZE];
char used[FSSIZE]; // blocks that the file system needs
struct superblock sb;
uint nbitmap = FSSIZE/BPB + 1;
uint ninodeblocks = NINODES/IPB + 1;
uint nmeta; // blocks before the data: boot, super, log, inodes, bit map
char *imgname;

void
fail(char *fmt, ...)
{
  va_list ap;

  fprintf(stderr, "fscheck: %s: ", imgname);
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fprintf(stderr, "\n");
  exit(1);
}

// The numbers of the disk are in intel byte order.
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

uchar*
block(uint b)
{
  if(b >= FSSIZE)
    fail("block %u is outside the file system", b);
  return img + b*BSIZE;
}

int
iszero(uchar *p, uint n)
{
  uint i;

  for(i = 0; i < n; i++)
    if(p[i] != 0)
      return 0;
  return 1;
}

// Count a block of data or of addresses as needed.
void
use(uint b, char *name)
{
  if(b < nmeta || b >= FSSIZE)
    fail("%s: block %u is not a data block", name, b);
  if(used[b])
    fail("%s: block %u is used twice", name, b);
  used[b] = 1;
}

// Read the inode inum: its fields and its NDIRECT+1 addresses.
void
rinode(uint inum, uint *type, uint *nlink, uint *size, uint *addrs)
{
  uchar *p;
  uint i;

  p = block(sb.inodestart + inum/IPB) + (inum%IPB)*sizeof(struct dinode);
  *type = getshort(p);
  if(getshort(p + 2) != 0 || getshort(p + 4) != 0)
    fail("inode %u names a device", inum);
  *nlink = getshort(p + 6);
  *size = getint(p + 8);
  for(i = 0; i < NDIRECT+1; i++)
    addrs[i] = getint(p + 12 + 4*i);
}

// Copy the size bytes of the inode inum to dst, block by block.
// Return the number of blocks that it takes, the indirect one too.
uint
rfile(uint inum, char *name, uint size, uint *addrs, uchar *dst)
{
  uint fbn, b, n, off, count;
  uchar *indirect;

  if(size > MAXFILE*BSIZE)
    fail("%s: %u bytes are more than the largest file", name, size);
  count = 0;
  indirect = 0;
  for(fbn = 0; fbn < MAXFILE; fbn++){
    if(fbn == NDIRECT && (size > NDIRECT*BSIZE || addrs[NDIRECT] != 0)){
      use(addrs[NDIRECT], name);
      indirect = block(addrs[NDIRECT]);
      count++;
    }
    if(fbn < NDIRECT)
      b = addrs[fbn];
    else if(indirect != 0)
      b = getint(indirect + 4*(fbn - NDIRECT));
    else
      b = 0;

    // The blocks of the file have addresses, and no block follows them.
    off = fbn*BSIZE;
    if(off >= size){
      if(b != 0)
        fail("%s: block %u lies after the end of the file", name, b);
      continue;
    }
    if(b == 0)
      fail("%s: no block for the bytes from %u", name, off);
    use(b, name);
    count++;

    n = size - off < BSIZE ? size - off : BSIZE;
    memmove(dst + off, block(b), n);
    if(!iszero(block(b) + n, BSIZE - n))
      fail("%s: block %u has bytes after the end of the file", name, b);
  }
  return count;
}

// The name that mkfs gives the file of path.
char*
shortname(char *path)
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

// Find name in the size bytes of the root directory at dir.
// Return its inode number, 0 if there is no such entry.
uint
lookup(uchar *dir, uint size, char *name)
{
  char padded[DIRSIZ];
  uint off, inum;

  if(strlen(name) > DIRSIZ)
    return 0;
  memset(padded, 0, sizeof(padded));
  memmove(padded, name, strlen(name));
  inum = 0;
  for(off = 0; off < size; off += sizeof(struct dirent)){
    if(getshort(dir + off) == 0)
      continue;
    if(memcmp(dir + off + 2, padded, DIRSIZ) != 0)
      continue;
    if(inum != 0)
      fail("%s: two entries in the root directory", name);
    inum = getshort(dir + off);
  }
  return inum;
}

int
main(int argc, char *argv[])
{
  static uchar dir[MAXFILE*BSIZE], data[MAXFILE*BSIZE], want[MAXFILE*BSIZE+1];
  uint i, b, inum, type, nlink, size, dirsize, count, nused, entries, off, n;
  uint addrs[NDIRECT+1];
  char *name;
  FILE *f;

  if(argc < 2){
    fprintf(stderr, "Usage: fscheck fs.img files...\n");
    exit(1);
  }
  imgname = argv[1];

  // The image is the whole file system, and a whole number of
  // sectors of the bridge's disk.
  if((f = fopen(imgname, "rb")) == 0){
    perror(imgname);
    exit(1);
  }
  n = fread(img, 1, sizeof(img), f);
  if(n != sizeof(img) || fgetc(f) != EOF)
    fail("the image is not %u bytes long", (uint)sizeof(img));
  fclose(f);
  if(sizeof(img) % SECSIZE != 0)
    fail("%u bytes are not a whole number of sectors", (uint)sizeof(img));

  // The super block, and the blocks before the data.
  sb.size = getint(block(1));
  sb.nblocks = getint(block(1) + 4);
  sb.ninodes = getint(block(1) + 8);
  sb.nlog = getint(block(1) + 12);
  sb.logstart = getint(block(1) + 16);
  sb.inodestart = getint(block(1) + 20);
  sb.bmapstart = getint(block(1) + 24);
  nmeta = 2 + LOGSIZE + ninodeblocks + nbitmap;
  if(sb.size != FSSIZE || sb.nblocks != FSSIZE - nmeta ||
     sb.ninodes != NINODES || sb.nlog != LOGSIZE || sb.logstart != 2 ||
     sb.inodestart != 2 + LOGSIZE ||
     sb.bmapstart != 2 + LOGSIZE + ninodeblocks)
    fail("the super block does not describe the layout");
  if(!iszero(block(1) + sizeof(struct superblock),
             BSIZE - sizeof(struct superblock)))
    fail("the super block has bytes after its numbers");
  if(!iszero(block(0), BSIZE))
    fail("the boot block is not empty");
  for(b = sb.logstart; b < sb.logstart + sb.nlog; b++)
    if(!iszero(block(b), BSIZE))
      fail("the log is not empty in block %u", b);
  for(b = 0; b < nmeta; b++)
    used[b] = 1;

  // The root directory: itself twice and one entry for each file.
  rinode(ROOTINO, &type, &nlink, &dirsize, addrs);
  if(type != T_DIR || nlink != 1)
    fail("inode %d is not the root directory", ROOTINO);
  if(dirsize == 0 || dirsize % BSIZE != 0)
    fail("the root directory has %u bytes, not whole blocks", dirsize);
  rfile(ROOTINO, "/", dirsize, addrs, dir);
  if(lookup(dir, dirsize, ".") != ROOTINO ||
     lookup(dir, dirsize, "..") != ROOTINO)
    fail("the root directory does not name itself");
  entries = 0;
  for(off = 0; off < dirsize; off += sizeof(struct dirent)){
    if(getshort(dir + off) != 0)
      entries++;
    else if(!iszero(dir + off, sizeof(struct dirent)))
      fail("an unused entry of the root directory has a name");
  }
  if(entries != argc - 2 + 2)
    fail("the root directory has %u entries for %d files", entries, argc - 2);

  // Each file: its entry, its inode and its bytes.
  for(i = 2; i < argc; i++){
    name = shortname(argv[i]);
    if((inum = lookup(dir, dirsize, name)) == 0)
      fail("%s: no entry in the root directory", name);
    if(inum != i)
      fail("%s: inode %u, not %u", name, inum, i);
    rinode(inum, &type, &nlink, &size, addrs);
    if(type != T_FILE || nlink != 1)
      fail("%s: inode %u is not a file with one name", name, inum);
    count = rfile(inum, name, size, addrs, data);

    if((f = fopen(argv[i], "rb")) == 0){
      perror(argv[i]);
      exit(1);
    }
    n = fread(want, 1, sizeof(want), f);
    fclose(f);
    if(n != size)
      fail("%s: %u bytes in the image, %u in %s", name, size, n, argv[i]);
    for(off = 0; off < size; off++)
      if(data[off] != want[off])
        fail("%s: byte %u differs from %s", name, off, argv[i]);
    printf("fscheck: %s: %u bytes in %u blocks\n", name, size, count);
  }

  // The inodes that no file has are free.
  for(inum = argc; inum < ninodeblocks*IPB; inum++)
    if(!iszero(block(sb.inodestart + inum/IPB) +
               (inum%IPB)*sizeof(struct dinode), sizeof(struct dinode)))
      fail("inode %u is not free", inum);
  if(!iszero(block(sb.inodestart), sizeof(struct dinode)))
    fail("inode 0 is not free");

  // Each block: the bit map marks it if and only if it is needed,
  // and a block that is not needed is empty.
  nused = 0;
  for(b = 0; b < FSSIZE; b++){
    if(((block(BBLOCK(b, sb))[b%BPB/8] >> (b%8)) & 1) != used[b])
      fail("block %u is %s, and the bit map says otherwise", b,
           used[b] ? "in use" : "free");
    if(used[b])
      nused++;
    else if(!iszero(block(b), BSIZE))
      fail("the free block %u is not empty", b);
  }
  for(b = FSSIZE; b < nbitmap*BPB; b++)
    if((block(BBLOCK(b, sb))[b%BPB/8] >> (b%8)) & 1)
      fail("the bit map marks block %u, after the file system", b);

  printf("fscheck: %s: %d files, %u of %d blocks in use, %d sectors\n",
         imgname, argc - 2, nused, FSSIZE, FSSIZE/BPS);
  exit(0);
}
