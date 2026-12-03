#!/bin/sh
#
# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# sched.sh: the time that clang takes at -O2 over a long basic block, and
# the run of the code it makes.
#
# Usage: test/sched.sh, in asc2-llvm after `make`
#
# sched/block.c keeps the value of a call across thousands of volatile
# stores in one basic block: two runs of 2048 around the call, and with
# -DLONG a run of 8192 after it. The scheduler of SelectionDAG that
# AlmISelLowering.cpp chooses takes time linear in the length of such a
# block, a third of a second for the longer one; LLVM's default took 10 s
# and 99 s, and a function of 32768 statements did not end in an hour.
# clang compiles each at -O2 with -S, and the check fails when it takes
# more than LIMIT seconds. This check alone reads the clock, since the time
# is what it guards. The assembly is then linked with sched/main.c and the
# start file of the C suite of asc2-tests and run on the emulator, where
# main.c checks the value that `twice` is passed and the value of `sink`
# that it finds, the result kept across the stores after the call and the
# last value of `sink`.
#
# The files it makes are in a directory of build/tmp that it removes when
# it exits. It prints a line for each check and exits with 1 when one has
# failed.

LLVM=build/bin
TESTS=test/sched
LIMIT=5
CSUITE=../asc2-tests
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace

cd "$(dirname "$0")/.." || exit 1

for tool in clang ld.lld; do
    if [ ! -x $LLVM/$tool ]; then
        echo "FAILED: $LLVM/$tool is not built; run make first"
        exit 1
    fi
done

for dir in ../asc2-tools/elf2fw ../asc2-tools/reftrace; do
    if ! make -s -C $dir > /dev/null; then
        echo "FAILED: make in $dir"
        exit 1
    fi
done

mkdir -p "$PWD/build/tmp" || exit 1
# A signal while mktemp runs is held until the shell has the path to
# remove; mktemp itself ignores it.
TMP=
held=
trap '[ -z "$TMP" ] || rm -rf "$TMP"' EXIT
trap 'held=1' HUP INT TERM
TMP=$(trap '' HUP INT TERM; mktemp -d "$PWD/build/tmp/sched.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1

failed=0

if ! $LLVM/clang --target=alm -c $CSUITE/c/start.s -o $TMP/start.o 2> $TMP/start.log; then
    cat $TMP/start.log
    echo "FAILED: the start file of the C suite"
    exit 1
fi

# check NAME ARG STORES FLAGS: compile block.c at -O2 with the flags within
# LIMIT seconds, then run the code with main.c, where `sink` must be ARG
# at the call and STORES at the end
check()
{
    name=$1 arg=$2 stores=$3
    shift 3
    timeout $LIMIT $LLVM/clang --target=alm -O2 "$@" -S $TESTS/block.c \
        -o $TMP/$name.s 2> $TMP/$name.log
    status=$?
    if [ $status -eq 124 ]; then
        echo "FAILED: sched/$name: clang -O2 took more than $LIMIT s"
        failed=1
        return
    elif [ $status -ne 0 ]; then
        cat $TMP/$name.log
        echo "FAILED: sched/$name: clang -O2 ended with status $status"
        failed=1
        return
    fi
    if ! $LLVM/clang --target=alm -c $TMP/$name.s -o $TMP/$name.o 2> $TMP/$name.log ||
       ! $LLVM/clang --target=alm -O2 -DARG=$arg -DSTORES=$stores -c $TESTS/main.c \
            -o $TMP/$name-main.o 2>> $TMP/$name.log ||
       ! $LLVM/ld.lld -T test/link/firmware.ld -o $TMP/$name.elf \
            $TMP/start.o $TMP/$name.o $TMP/$name-main.o 2>> $TMP/$name.log ||
       ! $ELF2FW $TMP/$name.elf $TMP/$name.bin > /dev/null 2>> $TMP/$name.log; then
        cat $TMP/$name.log
        echo "FAILED: sched/$name: the build of the program"
        failed=1
        return
    fi
    $REFTRACE -q -r -n 1000000 -o $TMP/$name.out $TMP/$name.bin 2> $TMP/$name.log
    status=$?
    if [ $status -ne 0 ]; then
        cat $TMP/$name.log
        echo "FAILED: sched/$name on the emulator (status $status; r0 is the number of the check of main.c)"
        failed=1
        return
    fi
    echo "passed: sched/$name: clang -O2 within $LIMIT s; twice($arg) with sink $arg at the call and $stores stores on the emulator"
}

check around 2048 4096
check after 0 8192 -DLONG

exit $failed
