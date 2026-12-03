#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# plant.sh: a compiler with a planted fault, for the check of run.sh. It
# runs the compiler on every file but a program of csmith, `p.c`, which it
# refuses or changes as MODE says:
#
#   compiler  it fails, as a compiler that stops on the program;
#   abort     the program calls `abort` once `main` has begun;
#   checksum  the program prints a wrong checksum of its globals.
#
# Usage: plant.sh MODE COMPILER [ARG...]

mode=$1
shift

source=
for arg; do
    case $arg in
    */p.c) source=$arg ;;
    esac
done
if [ -z "$source" ]; then
    exec "$@"
fi

planted=${source%.c}-planted.c
case $mode in
compiler)
    echo "plant.sh: the planted failure of the compiler" >&2
    exit 1
    ;;
abort)
    sed -e 's/^\( *\)platform_main_begin();/&\1abort();/' $source > $planted
    ;;
checksum)
    sed -e 's/crc32_context ^ 0xFFFFFFFFUL/crc32_context ^ 0xFFFFFFFEUL/' $source > $planted
    ;;
*)
    echo "plant.sh: Invalid mode '$mode'" >&2
    exit 1
    ;;
esac
if cmp -s $source $planted; then
    echo "plant.sh: nothing to change in $source for $mode" >&2
    exit 1
fi

# the same arguments, with the changed program in place of the program
for arg; do
    shift
    if [ "$arg" = "$source" ]; then
        set -- "$@" "$planted"
    else
        set -- "$@" "$arg"
    fi
done
exec "$@"
