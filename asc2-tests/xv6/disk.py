# Reads a disk of xv6 on the computer that runs the tests, as `asc_krffs`
# reads a disk of Rach2. `../../asc2-xv6/fs.h` describes the format: blocks
# of 512 bytes, the super block in block 1, inodes of 64 bytes, and a
# directory as a file of entries of 16 bytes.
#
#     disk.py ls IMAGE DIRECTORY the lines that `ls` of xv6 prints
#     disk.py cat IMAGE FILE     the bytes of the file
#     disk.py sectors IMAGE FILE for each block of the file, the number of
#                                the 4 KB sector of the disk that holds it
import struct
import sys

BSIZE = 512  # bytes in a block
BPS = 8      # blocks in a sector of the disk
ROOTINO = 1  # the inode of the root directory
NDIRECT = 12 # block addresses in an inode; one more names a block of addresses
INODE_SIZE = 64
ENTRY_SIZE = 16


# The type, the size and the block addresses of an inode. The sixth word of
# the super block, which is block 1, is the block where the inodes start.
def inode(disk, number):
    start = struct.unpack_from("<I", disk, BSIZE + 20)[0]
    fields = struct.unpack_from("<hhhhI13I", disk, start * BSIZE + number * INODE_SIZE)
    return fields[0], fields[4], fields[5:]


# The numbers of the blocks that hold the bytes of a file, in their order
def blocks(disk, number):
    _, size, addresses = inode(disk, number)
    count = (size + BSIZE - 1) // BSIZE
    numbers = list(addresses[:NDIRECT])
    if count > NDIRECT:
        numbers += struct.unpack_from(f"<{BSIZE // 4}I", disk, addresses[NDIRECT] * BSIZE)
    return numbers[:count]


def data(disk, number):
    size = inode(disk, number)[1]
    return b"".join(disk[block * BSIZE:(block + 1) * BSIZE] for block in blocks(disk, number))[:size]


# The names of a directory, each with the number of its inode. An entry with
# the number 0 is free.
def entries(disk, number):
    content = data(disk, number)
    for at in range(0, len(content), ENTRY_SIZE):
        entry, name = struct.unpack_from("<H14s", content, at)
        if entry != 0:
            yield name.rstrip(b"\0").decode("ascii"), entry


def lookup(disk, path):
    number = ROOTINO
    for part in path.split("/"):
        if part:
            number = dict(entries(disk, number)).get(part)
            if number is None:
                sys.exit(f"Failed to find '{path}' on the disk")
    return number


if len(sys.argv) != 4 or sys.argv[1] not in ("ls", "cat", "sectors"):
    sys.exit("Usage:\n\tdisk.py ls|cat|sectors <path to the disk image> <path on the disk>")

command, image_path, path = sys.argv[1:]
with open(image_path, "rb") as image:
    disk = image.read()
number = lookup(disk, path)

if command == "ls":
    for name, entry in entries(disk, number):
        kind, size, _ = inode(disk, entry)
        print(f"{name:<14} {kind} {entry} {size}")
elif command == "cat":
    sys.stdout.buffer.write(data(disk, number))
else:
    for block in blocks(disk, number):
        print(block // BPS)
