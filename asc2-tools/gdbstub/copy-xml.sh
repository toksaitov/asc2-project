#!/bin/sh
#
# copy-xml.sh: copy the target description of Alm into the debugger, the
# emulator and the kernels that serve or read it, or check that the copies are
# current.
#
# Usage: copy-xml.sh [--root DIR] DEST
#        copy-xml.sh --check [--root DIR] DEST
#        copy-xml.sh --check
#
# DEST is gdb, qemu, linux or rach2. The description has one home, this
# folder; GDB's gdb/features/, QEMU's gdb-xml/, Linux's
# arch/alm/kernel/gdb-xml/ and Rach2's sys/debug/gdb-xml/ hold copies. The
# root is the folder laid out as the tree of the program: by default the
# platform's asc2-gdb, asc2-qemu, asc2-linux/linux/arch/alm/kernel or
# asc2-rach2, the first three of which their Makefiles copy into the unpacked
# tree, or DIR, such as the unpacked tree itself. DIR is not empty.
#
# With --check nothing is written: the script fails if a copy is missing or
# differs from its source, and names it. --check with neither DEST nor
# --root checks the four copies of the platform; a root is one program's tree,
# so --root needs a DEST.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
platform=$(cd "$here/../.." && pwd)
files="target.xml alm-core.xml alm-sys.xml alm-dot.xml"

usage()
{
    echo "Usage: copy-xml.sh [--root DIR] gdb|qemu|linux|rach2" >&2
    echo "       copy-xml.sh --check [--root DIR] gdb|qemu|linux|rach2" >&2
    echo "       copy-xml.sh --check" >&2
    exit 2
}

check=0
root=
while [ $# -gt 0 ]; do
    case $1 in
    --check)
        check=1
        ;;
    --root)
        [ $# -ge 2 ] || usage
        if [ -z "$2" ]; then
            echo "Invalid root: ''" >&2
            usage
        fi
        root=$2
        shift
        ;;
    -*)
        usage
        ;;
    *)
        break
        ;;
    esac
    shift
done

if [ $# -eq 1 ]; then
    case $1 in
    gdb|qemu|linux|rach2)
        dests=$1
        ;;
    *)
        echo "Invalid destination: '$1'" >&2
        usage
        ;;
    esac
elif [ $# -eq 0 ] && [ "$check" = 1 ] && [ -z "$root" ]; then
    dests="gdb qemu linux rach2"
else
    usage
fi

status=0
for dest in $dests; do
    case $dest in
    gdb)
        dst=${root:-$platform/asc2-gdb}/gdb/features
        ;;
    qemu)
        dst=${root:-$platform/asc2-qemu}/gdb-xml
        ;;
    linux)
        dst=${root:-$platform/asc2-linux/linux/arch/alm/kernel}/gdb-xml
        ;;
    rach2)
        dst=${root:-$platform/asc2-rach2}/sys/debug/gdb-xml
        ;;
    esac
    if [ "$check" = 0 ]; then
        mkdir -p "$dst"
    fi
    for file in $files; do
        if [ "$check" = 1 ]; then
            if [ ! -f "$dst/$file" ]; then
                echo "Invalid copy: '$dst/$file' is missing" >&2
                status=1
            elif ! cmp -s "$here/$file" "$dst/$file"; then
                echo "Invalid copy: '$dst/$file' differs from '$here/$file'" >&2
                status=1
            fi
        else
            cp "$here/$file" "$dst/$file"
        fi
    done
done
exit $status
