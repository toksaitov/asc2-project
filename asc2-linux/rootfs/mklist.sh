#!/bin/sh
#
# mklist.sh: prints the list of an initramfs that holds the tree of a root,
# in the format that the kernel's `usr/gen_init_cpio` reads.
#
# Usage: mklist.sh root_directory
#
# Each directory, file and symbolic link of the tree gets one line, with its
# mode and the owner root, uid and gid 0:
#
#     dir NAME MODE 0 0
#     file NAME SOURCE MODE 0 0
#     slink NAME TARGET 0777 0 0
#
# A parent comes before what it holds. The list adds `/dev/console`, the
# device of the console, since the kernel opens it for `/init` before
# anything can make it.

set -eu

if [ $# -ne 1 ]; then
    echo "Usage: mklist.sh root_directory" >&2
    exit 2
fi

root=${1%/}
if [ ! -d "$root" ]; then
    echo "Failed to read the root: '$1'" >&2
    exit 1
fi

find "$root" -mindepth 1 | LC_ALL=C sort | while read -r path; do
    name=${path#"$root"}
    if [ -L "$path" ]; then
        echo "slink $name $(readlink "$path") 0777 0 0"
    elif [ -d "$path" ]; then
        echo "dir $name $(stat -c %a "$path") 0 0"
    elif [ -f "$path" ]; then
        echo "file $name $path $(stat -c %a "$path") 0 0"
    else
        echo "Invalid file of the root: '$path' is no directory, file or link" >&2
        exit 1
    fi
done

echo "nod /dev/console 0600 0 0 c 5 1"
