#!/bin/sh
#
# copy-lib.sh: copy the C of the platform's runtime library that the kernel
# needs into linux/arch/alm/lib, or check that the copies are current.
#
# Usage: copy-lib.sh [--check]
#
# The machine has no instruction that divides, so the compiler calls
# functions for a division and for a remainder of 32-bit numbers. The kernel
# links no library of the compiler and carries their source itself. The
# source has one home, the runtime library of clang in asc2-llvm, which
# compiles the kernel; the files here are copies. The kernel has its own C
# for the 64-bit shifts, multiplication and comparison (GENERIC_LIB_* of
# arch/alm/Kconfig), so nothing more is copied.
#
# With --check nothing is written: the script fails if a copy differs from its
# source, and names it.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../asc2-llvm/lib
dst=$here/../linux/arch/alm/lib
files="division.c"

check=0
if [ "${1:-}" = "--check" ]; then
    check=1
fi

status=0
for file in $files; do
    if [ ! -f "$src/$file" ]; then
        echo "Failed to find '$src/$file'" >&2
        exit 1
    fi
    if [ "$check" = 1 ]; then
        if ! cmp -s "$src/$file" "$dst/$file"; then
            echo "Invalid copy: '$dst/$file' differs from '$src/$file'" >&2
            status=1
        fi
    else
        cp "$src/$file" "$dst/$file"
    fi
done
exit $status
