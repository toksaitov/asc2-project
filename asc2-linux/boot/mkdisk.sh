#!/bin/sh
#
# mkdisk.sh: makes the disk that the loader of `loader.s` starts a kernel
# from.
#
# Usage: mkdisk.sh kernel_binary load_address entry_address command_line disk_image [disk_kb]
#
# The kernel is a file of the bytes that go into RAM as they are, the first
# of them at the load address, as `llvm-objcopy -O binary` makes it from a
# linked kernel. The two addresses are physical addresses, the ones that
# the kernel was linked with, such as 0x00001000, and the command line is
# one argument, which may be empty. The disk is written in sectors of 4096
# bytes, as the comment of `loader.s` describes it:
#
#     sector 0    1 KB of zeros; the header, four words with the low byte
#                 first: the magic number, the load address, the size of
#                 the kernel in bytes, the entry; then the command line and
#                 a zero byte
#     sector 1... the kernel, with zeros after it up to the end of its last
#                 sector
#
# The sectors after the kernel are left for a file system. With `disk_kb`
# the disk gets that many KB in all, and those sectors are full of zeros;
# without it the disk ends with the kernel.
#
# The script refuses what the loader would refuse or what no machine can
# hold: a kernel below 0x1000, where the loader keeps the sector 0, or one
# whose last sector passes the 8 MB of RAM that end at 0x800000, since the
# loader reads whole sectors into RAM; an entry outside the kernel, a
# command line that does not fit in its place, and a disk too small for the
# kernel. The addresses and the size of the disk in KB are words of 32
# bits, so that no sum of them passes what the shell's numbers hold. It
# refuses a disk image that is the kernel itself or a directory as well,
# and writes the disk first in a new file beside it, which `mktemp` names,
# so that a run that fails or is stopped leaves no half of a disk and no two
# runs write the same file.

set -eu

MAGIC=0x4b4d4c41 # the bytes "ALMK"
SECTOR=4096
HEADER_AT=1024   # the place of the header in the sector 0, after the room of the vector table
HEADER=16
CMDLINE_MAX=2031 # the command line and its zero byte end where the stack of the loader starts
LOAD_MIN=0x1000  # the first address after the sector 0 in RAM
RAM_END=0x800000 # the end of the most RAM that a machine has

# Prints the number $1 as the four bytes of a word, the low byte first.
word()
{
    printf "$(printf '\\%03o\\%03o\\%03o\\%03o' \
        $(($1 & 255)) $(($1 >> 8 & 255)) $(($1 >> 16 & 255)) $(($1 >> 24 & 255)))"
}

# Prints $1 zero bytes.
zeros()
{
    dd if=/dev/zero bs=1 count="$1" 2> /dev/null
}

# Tells whether $1 is a number of 32 bits as the shell reads one: decimal
# with no leading zero, which would make it octal, or hex of at most eight
# digits after `0x`.
is_word()
{
    case $1 in
        0x | 0x*[!0-9a-fA-F]* | 0x?????????*) return 1 ;;
        0x*) return 0 ;;
        '' | *[!0-9]* | 0?* | ???????????*) return 1 ;;
        *) [ "$1" -le 4294967295 ] ;;
    esac
}

if [ $# -ne 5 ] && [ $# -ne 6 ]; then
    echo "Usage: mkdisk.sh kernel_binary load_address entry_address command_line disk_image [disk_kb]" >&2
    exit 2
fi

kernel=$1
cmdline=$4
disk=$5

if [ ! -r "$kernel" ]; then
    echo "Failed to read the kernel: '$kernel'" >&2
    exit 1
fi
size=$(($(wc -c < "$kernel")))
# The bytes that the loader moves into RAM: the kernel's sectors, the last one whole
sectors_size=$(((size + SECTOR - 1) / SECTOR * SECTOR))

if [ -e "$disk" ] && [ "$kernel" -ef "$disk" ]; then
    echo "Invalid disk image: '$disk' is the kernel" >&2
    exit 1
fi
if [ -d "$disk" ]; then
    echo "Invalid disk image: '$disk' is a directory" >&2
    exit 1
fi

if ! is_word "$2"; then
    echo "Invalid load address: '$2'" >&2
    exit 1
fi
load=$(($2))

if ! is_word "$3"; then
    echo "Invalid entry address: '$3'" >&2
    exit 1
fi
entry=$(($3))

# The load address is at most RAM_END before RAM_END - load is taken, so
# the difference is no negative number.
if [ $((load % 4)) -ne 0 ] || [ "$load" -lt $((LOAD_MIN)) ] || [ "$load" -gt $((RAM_END)) ] ||
   [ "$sectors_size" -gt $((RAM_END - load)) ]; then
    echo "Invalid load address: the $sectors_size bytes of the sectors of the kernel at '$2' do not lie in RAM from 0x1000 to 0x800000" >&2
    exit 1
fi

if [ $((entry % 4)) -ne 0 ] || [ "$entry" -lt "$load" ] || [ "$entry" -ge $((load + size)) ]; then
    echo "Invalid entry address: '$3' is no instruction of a kernel of $size bytes at '$2'" >&2
    exit 1
fi

# The length in bytes, whatever the characters are
cmdline_size=$(($(printf '%s' "$cmdline" | wc -c)))
if [ "$cmdline_size" -gt "$CMDLINE_MAX" ]; then
    echo "Invalid command line: $cmdline_size bytes, and at most $CMDLINE_MAX fit" >&2
    exit 1
fi

# The sector 0 and the sectors of the kernel
used=$((SECTOR + sectors_size))
total=$used
if [ $# -eq 6 ]; then
    if ! is_word "$6" || [ $(($6 % 4)) -ne 0 ] || [ $(($6 * 1024)) -lt "$used" ]; then
        echo "Invalid disk size: '$6' KB; the size is a multiple of 4 KB, and the sector 0 and the kernel take $((used / 1024)) KB" >&2
        exit 1
    fi
    total=$(($6 * 1024))
fi

# The disk is made in a new file beside it and takes the disk's name when
# it is whole. `mktemp` makes the file for its owner alone; the disk gets
# the mode of any new file.
part=
trap '[ -z "$part" ] || rm -f "$part"' EXIT
trap 'exit 1' HUP INT TERM
part=$(mktemp "$(dirname "$disk")/.mkdisk.XXXXXX")
chmod "$(printf '%o' $((0666 & ~0$(umask))))" "$part"

{
    zeros "$HEADER_AT"
    word $((MAGIC))
    word "$load"
    word "$size"
    word "$entry"
    printf '%s' "$cmdline"
    zeros $((SECTOR - HEADER_AT - HEADER - cmdline_size))

    cat "$kernel"
    zeros $((used - SECTOR - size))
} > "$part"

# The sectors that are left for a file system
if [ "$total" -gt "$used" ]; then
    dd if=/dev/zero bs="$SECTOR" count=$(((total - used) / SECTOR)) 2> /dev/null >> "$part"
fi

# rename(2) alone: mv would put the disk inside a folder that another program
# has made at the disk path meanwhile, and rename fails there instead
if ! perl -e 'rename($ARGV[0], $ARGV[1]) or die "$!\n"' -- "$part" "$disk"; then
    rm -f "$part"
    echo "The new disk could not take the place of '$disk' (has it become a folder?): nothing was replaced" >&2
    exit 1
fi
