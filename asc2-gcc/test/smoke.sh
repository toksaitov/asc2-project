#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# Compiles `smoke/f.c` and `smoke/main.c` with alm-elf-gcc, each on its own,
# links them after the start file of the C suite of `asc2-tests` and runs
# the image in the emulator without a screen. The start file parks the CPU
# with 0x600d in r0 when `main` returns 0, and asc_reftrace then exits 0.
# The objects are linked twice: by `ld.lld` itself, and by the driver with
# -nostdlib, which leaves out libgcc. `smoke/divide.c` calls `__divsi3` of
# libgcc, so the driver with -nostdlib must fail to link it, and must link
# it with `-lgcc` named, and the image must run. Last, `-p` and `-pg`, for
# which the port has no profiler, must end the compiler with an error and
# status 1, not with an internal error.
#
#     sh test/smoke.sh
#
# The script needs `make` in this directory, `make` in `../asc2-llvm`, and
# `make` in `../asc2-assembler` and `../asc2-tools`.

cd "$(dirname "$0")/.." || exit 1

GCC="build/install/bin/alm-elf-gcc -O2"
LLVM=../asc2-llvm
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace

fail()
{
    echo "FAILED: smoke ($1)"
    exit 1
}

# The scratch of this run, a directory of its own under build/tmp, which
# the script removes on every exit. A signal while mktemp runs is held
# until the shell has the path to remove.
mkdir -p build/tmp || exit 1
TMP=
held=
trap '[ -z "$TMP" ] || rm -rf "$TMP"' EXIT
trap 'held=1' HUP INT TERM
TMP=$(trap '' HUP INT TERM; mktemp -d "$(pwd)/build/tmp/smoke.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1

$ASA -c ../asc2-tests/c/start.s $TMP/start.o > /dev/null || fail start.s
$GCC -c -o $TMP/f.o test/smoke/f.c || fail f.c
$GCC -c -o $TMP/main.o test/smoke/main.c || fail main.c

# run NAME: makes the image of NAME.elf and runs it
run()
{
    $ELF2FW $TMP/$1.elf $TMP/$1.bin || fail "$1 elf2fw"
    $REFTRACE -q -r -n 50000000 $TMP/$1.bin > $TMP/$1.log 2>&1 ||
        fail "$1 run"
}

$LLVM/build/bin/ld.lld -T $LLVM/test/link/firmware.ld -o $TMP/smoke.elf \
    $TMP/start.o $TMP/f.o $TMP/main.o || fail link
run smoke
$GCC -nostdlib -T $LLVM/test/link/firmware.ld -o $TMP/driver.elf \
    $TMP/start.o $TMP/f.o $TMP/main.o || fail "link by the driver"
run driver

$GCC -c -o $TMP/divide.o test/smoke/divide.c || fail divide.c
if $GCC -nostdlib -T $LLVM/test/link/firmware.ld -o $TMP/nolibgcc.elf \
        $TMP/start.o $TMP/divide.o > $TMP/nolibgcc.log 2>&1; then
    fail "-nostdlib links libgcc"
fi
if ! grep -q 'undefined symbol: __divsi3' $TMP/nolibgcc.log; then
    cat $TMP/nolibgcc.log
    fail "-nostdlib fails for another reason"
fi
$GCC -nostdlib -T $LLVM/test/link/firmware.ld -o $TMP/divide.elf \
    $TMP/start.o $TMP/divide.o -lgcc || fail "link with -lgcc"
run divide

for opt in -p -pg; do
    $GCC $opt -c -o $TMP/profile.o test/smoke/f.c > $TMP/profile.log 2>&1
    status=$?
    if [ $status -ne 1 ] ||
            ! grep -q 'error: profiling is not supported on Alm' $TMP/profile.log ||
            grep -q 'internal compiler error' $TMP/profile.log; then
        cat $TMP/profile.log
        fail "$opt is not refused with an error (status $status)"
    fi
done
echo "passed: smoke"
