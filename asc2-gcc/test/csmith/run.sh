#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# run.sh: csmith's random programs built for Alm and compared with the
# host, through test/hunt/hunt.sh of asc2-llvm with the toolchain that CC
# names. Each seed is built at -O0 and at -O2, and each run must print what
# the program prints on the host. At least COMPARE (1000) seeds must be
# compared at each level.
#
# Usage: CC=clang sh test/csmith/run.sh [FIRST LAST], or CC=gcc, in
#        asc2-gcc after `make` in ../asc2-llvm, and for GCC `make` here
#        with its libgcc; seeds 1 to 1200 unless FIRST and LAST say
#        otherwise. JOBS (2) programs run at once.
#
# CC names the toolchain, which the script passes to hunt.sh: clang is
# `clang --target=alm` with the runtime library of clang, gcc is
# `alm-elf-gcc` with libgcc. When the one named is not built, the script
# says so and stops; it takes no other in its place. The flags of the hunt
# stay as hunt.sh gives them: 32-bit `int`, signed `char`, no floating
# point, `-malign-double` and the aliasing flags.
#
# Before the seeds, plant.sh plants a fault in the compiler for seed 1: a
# compiler failure, an `abort` and a wrong checksum must each fail. Then
# every seed must have an outcome. A host skip, a build failure or a run
# without an end within the bound of the hunt is named and counted, and is
# no comparison; a different output and a build failure fail. About one
# seed in eight runs longer than 10 s on the host and is skipped, so the
# seeds run to 1200 for COMPARE comparisons. A run with fewer comparisons
# at either level fails, as does a run of a few seeds that FIRST and LAST
# choose. hunt.sh works in build/tmp/csmith/CC/, which also holds its build
# of csmith.

cd "$(dirname "$0")/../.." || exit 1
top=$(pwd)

LLVM=$top/../asc2-llvm
HUNT=$LLVM/test/hunt/hunt.sh
FIRST=${1:-1}
LAST=${2:-1200}
COMPARE=1000

compiler=$CC
unset CC
case $compiler in
clang)
    cc="$LLVM/build/bin/clang --target=alm"
    rt=$LLVM/build/lib/clang/23/lib/alm/libclang_rt.builtins.a
    ;;
gcc)
    cc=$top/build/install/bin/alm-elf-gcc
    if [ ! -x $cc ]; then
        echo "FAILED: csmith/gcc: build/install/bin/alm-elf-gcc is not built; run make first"
        exit 1
    fi
    rt=$($cc -print-libgcc-file-name)
    ;;
*)
    echo "Usage: CC=clang sh test/csmith/run.sh [FIRST LAST], or CC=gcc"
    exit 1
    ;;
esac
if [ ! -f "$rt" ]; then
    echo "FAILED: csmith/$compiler: the runtime library $rt is not built"
    exit 1
fi

export HUNT_RT=$rt
export HUNT_OUT=$top/build/tmp/csmith/$compiler
log=$HUNT_OUT/csmith.log

# The planted faults: each must give its line for seed 1 at both levels.
failed=0
for plant in "compiler:build: csmith/1 at -O[02] (plant.sh; see " \
        "abort:FAILED: csmith/1 at -O[02] (the output differs; " \
        "checksum:FAILED: csmith/1 at -O[02] (the output differs; "; do
    mode=${plant%%:*} line=${plant#*:}
    HUNT_CC="$top/test/csmith/plant.sh $mode $cc" sh $HUNT csmith 1 1 > /dev/null
    if [ "$(grep -c "^$line" $log)" -ne 2 ]; then
        echo "FAILED: csmith/$compiler: the planted $mode did not fail at both levels (see $log)"
        failed=1
    fi
done
if [ $failed -ne 0 ]; then
    exit 1
fi

# The seeds
HUNT_CC=$cc sh $HUNT csmith $FIRST $LAST
status=$?
for level in -O0 -O2; do
    compared=$(grep -c "^passed: csmith/[0-9]* at $level\$" $log)
    echo "csmith/$compiler at $level: $compared compared of $((LAST - FIRST + 1)) seeds"
    if [ $compared -lt $COMPARE ]; then
        echo "FAILED: csmith/$compiler at $level: $compared comparisons, fewer than $COMPARE"
        status=1
    fi
done
if [ $status -ne 0 ] || grep -q '^build: ' $log; then
    exit 1
fi
