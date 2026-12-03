#!/bin/sh
#
# mkpart.sh: puts a file system on a disk of `boot/mkdisk.sh` as its first
# partition, which the kernel names `/dev/almda1`.
#
# Usage: mkpart.sh disk_image fs_image [align_secs]
#
# The disk grows with zeros to the next boundary of 1 MB after the kernel,
# and the file system goes there. With `align_secs` the boundary is that
# many sectors instead: 1 puts the file system right after the kernel, for
# a disk that must fit in a small flash. The sector 0 gets a partition
# table of the PC's kind, which the kernel reads with
# CONFIG_MSDOS_PARTITION: the first of its four entries at byte 446 and the
# bytes 0x55 0xAA at byte 510. The loader copies the sector 0 to the page 0
# of RAM, where those bytes lie in the vector table, and `head.S` fills all
# 256 vectors before the first interrupt, so the table changes nothing of
# the boot. An entry, with the low byte of each number first:
#
#     byte 0      0x00, a partition that is not active
#     bytes 1-3   0xFE 0xFF 0xFF, the first sector in cylinders, heads and
#                 sectors, which no machine of today reads
#     byte 4      0x83, a file system of Linux
#     bytes 5-7   0xFE 0xFF 0xFF, the last sector, likewise
#     bytes 8-11  the first sector of the partition
#     bytes 12-15 its number of sectors
#
# The kernel counts the table's sectors in the disk's own sectors of 4096
# bytes, as the bridge's disk reports them.
#
# The script refuses a disk that `boot/mkdisk.sh` has not made, with no
# magic number "ALMK" at byte 1024, and one whose table is not empty, so
# that a wrong path does not lose another image's partitions.

set -eu

SECTOR=4096
ALIGN=256 # sectors in 1 MB, unless the third argument says
TABLE_AT=446
HEADER_AT=1024 # the header of mkdisk.sh, which starts with the magic number

# Prints the number $1 as the four bytes of a word, the low byte first.
word()
{
    printf "$(printf '\\%03o\\%03o\\%03o\\%03o' \
        $(($1 & 255)) $(($1 >> 8 & 255)) $(($1 >> 16 & 255)) $(($1 >> 24 & 255)))"
}

if [ $# -ne 2 ] && [ $# -ne 3 ]; then
    echo "Usage: mkpart.sh disk_image fs_image [align_secs]" >&2
    exit 2
fi

disk=$1
fs=$2
if [ $# -eq 3 ]; then
    case $3 in
    ''|*[!0-9]*|0*)
        echo "Invalid alignment: '$3' is not a number of sectors above 0" >&2
        exit 1
        ;;
    esac
    # the table holds sectors in four bytes, and more than ten digits would
    # overflow the shell's numbers
    if [ ${#3} -gt 10 ] || [ "$3" -gt 4294967295 ]; then
        echo "Invalid alignment: '$3' is more sectors than the table's four bytes hold" >&2
        exit 1
    fi
    ALIGN=$3
fi

if [ ! -w "$disk" ]; then
    echo "Failed to read the disk: '$disk'" >&2
    exit 1
fi
# The grown disk takes the old one's place by a rename, which would put a
# file where a link was and leave the disk's other names as they were: the
# disk must be a plain file with one name. Its path starts with a directory
# for `find`, `mktemp`, `cp` and `mv`, so that a name with a dash in front is
# not an option to them, and a failed `find` prints nothing and refuses too
case $disk in
/*|./*) disk_path=$disk ;;
*) disk_path=./$disk ;;
esac
if [ -L "$disk" ] || [ "$(find "$disk_path" -prune -type f -links 1 2> /dev/null)" != "$disk_path" ]; then
    echo "Invalid disk: '$disk' is a link or has other names; give the disk file itself" >&2
    exit 1
fi
# One run at a time on a disk: a second run would read the disk while the
# first one changes it, and the last copy to take its place would win. The
# lock is a directory beside the disk, which mkdir makes or refuses at once;
# the script removes it at its end, on a signal too, and one left behind by a
# run that was killed outright is named in the message
lock_dir=$disk_path.lock
if ! mkdir "$lock_dir" 2> /dev/null; then
    if [ -d "$lock_dir" ] && [ ! -L "$lock_dir" ]; then
        echo "Another run of mkpart.sh has '$disk' ($lock_dir is there); if none runs, remove $lock_dir and run again" >&2
    else
        echo "The lock $lock_dir for '$disk' could not be made (a folder that may not be written, a full disk, or a file of that name); nothing was done" >&2
    fi
    exit 1
fi
trap 'rmdir "$lock_dir"' EXIT
trap 'exit 1' HUP INT TERM
if [ ! -r "$fs" ]; then
    echo "Failed to read the file system: '$fs'" >&2
    exit 1
fi
# "-" would be standard input to `cat`, so the path starts with a directory
case $fs in
/*|./*) fs_path=$fs ;;
*) fs_path=./$fs ;;
esac

disk_size=$(($(wc -c < "$disk")))
fs_size=$(($(wc -c < "$fs")))
if [ $((disk_size % SECTOR)) -ne 0 ] || [ "$disk_size" -lt "$SECTOR" ]; then
    echo "Invalid disk: '$disk' is $disk_size bytes, not whole sectors of $SECTOR" >&2
    exit 1
fi
if [ $((fs_size % SECTOR)) -ne 0 ] || [ "$fs_size" -eq 0 ]; then
    echo "Invalid file system: '$fs' is $fs_size bytes, not whole sectors of $SECTOR" >&2
    exit 1
fi

if [ "$(dd if="$disk" bs=1 skip="$HEADER_AT" count=4 2> /dev/null)" != ALMK ]; then
    echo "Invalid disk: '$disk' is not a disk of mkdisk.sh, with ALMK at byte $HEADER_AT" >&2
    exit 1
fi
# All 66 bytes of the table and its mark, read in full: a short read that
# found only zeros would pass for an empty table
table=$(dd if="$disk" bs=1 skip="$TABLE_AT" count=66 2> /dev/null | od -An -v -tx1 | tr -d ' \n')
if [ ${#table} -ne 132 ]; then
    echo "Invalid disk: could not read the 66 bytes of the partition table of '$disk' at byte $TABLE_AT" >&2
    exit 1
fi
# The shell itself looks for a digit other than 0, so that no failed
# command can leave an empty answer that passes for an empty table
case $table in
*[!0]*)
    echo "Invalid disk: '$disk' has a partition table already" >&2
    exit 1
    ;;
esac

start=$(((disk_size / SECTOR + ALIGN - 1) / ALIGN * ALIGN))
count=$((fs_size / SECTOR))
# The table holds the first sector and the number of sectors in four bytes
# each, and the padding up to the first sector is written as zeros, so an
# alignment is refused before anything is written when the file system would
# end past what four bytes hold, or when the grown copy would not fit in the
# free space beside the disk
if [ "$start" -gt 4294967295 ] || [ $((start + count)) -gt 4294967296 ]; then
    echo "Invalid alignment: the file system would start at sector $start and end past sector 4294967295, which the table's four bytes cannot hold" >&2
    exit 1
fi
need_kb=$(((start * SECTOR + fs_size) / 1024 + 1))
free_kb=$(df -Pk "$(dirname "$disk_path")" | awk 'NR == 2 { print $4 }')
case $free_kb in
''|*[!0-9]*)
    echo "The free space beside '$disk' could not be read: nothing was written" >&2
    exit 1
    ;;
esac
if [ "$free_kb" -lt "$need_kb" ]; then
    echo "The disk with the file system for '$disk' needs $need_kb KB beside it, and $free_kb KB are free: nothing was written" >&2
    exit 1
fi

# The table is made in a file of its own and checked before anything is
# appended to the disk: in a pipe, a step that failed would leave a part of
# it written and the script ending well, and a failure after the appends
# would leave a disk grown with no table. The file lies beside the disk, in
# the build of the clone, as the scratch of the clone does
table_file=$(mktemp "$disk_path.table.XXXXXX")
trap 'rm -f "$table_file"; rmdir "$lock_dir"' EXIT
{
    printf '\000\376\377\377\203\376\377\377'
    word "$start"
    word "$count"
    dd if=/dev/zero bs=1 count=48 2> /dev/null
    printf '\125\252'
} > "$table_file"
# a string compare, so that a size that is not a number fails too
if [ "$(wc -c < "$table_file" | tr -d ' ')" != 66 ]; then
    echo "The partition table for '$disk' has not come out as 66 bytes" >&2
    exit 1
fi

# The disk grows in a copy beside it, which takes its place only once it is
# whole and of its size: a step that fails on the way, on a full disk too,
# leaves the disk as it was
new_disk=$(mktemp "$disk_path.new.XXXXXX")
trap 'rm -f "$table_file" "$new_disk"; rmdir "$lock_dir"' EXIT
cp -p "$disk_path" "$new_disk"
# The test, since a dd of no blocks may empty the file it appends to.
if [ "$start" -gt $((disk_size / SECTOR)) ]; then
    dd if=/dev/zero bs="$SECTOR" count=$((start - disk_size / SECTOR)) 2> /dev/null >> "$new_disk"
fi
cat "$fs_path" >> "$new_disk"
dd if="$table_file" of="$new_disk" bs=1 seek="$TABLE_AT" conv=notrunc 2> /dev/null
if [ "$(wc -c < "$new_disk" | tr -d ' ')" != $((start * SECTOR + fs_size)) ]; then
    echo "The disk with the file system for '$disk' has not come out as $((start * SECTOR + fs_size)) bytes" >&2
    exit 1
fi
# rename(2) alone: mv would put the copy inside a folder that another program
# has made at the disk path meanwhile, and rename fails there instead
if ! perl -e 'rename($ARGV[0], $ARGV[1]) or die "$!\n"' -- "$new_disk" "$disk_path"; then
    echo "The grown copy could not take the place of '$disk' (has it become a folder?): nothing was replaced" >&2
    exit 1
fi
