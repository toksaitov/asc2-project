#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# Checks that alm-elf-gcc calls as clang, TinyCC and asa do. `gcc.c`,
# `clang.c` and `tcc.c` each define the same functions under their own
# prefix, from `callee.h`, and call the others' with `caller.h`: many
# arguments, varargs, structures by value and as results, `long long`
# passed and returned, a char or a short returned extended to 32 bits, and
# a structure with a member of `__attribute__((aligned))` with no number,
# which each compiler must lay out in 8 bytes.
# `gcc.c` and `clang.c` also define the functions of `complex_callee.h`,
# which TinyCC lacks, and call each other's with `complex_caller.h`: a
# `_Complex float` and a `_Complex double` between two ints, each returned
# through the hidden argument. `gcc.c` adds a frame of 64 KB, the return
# address and variables named like the registers, and `asm.s` calls and is
# called by GCC's code; it calls a function of GCC and one of clang with
# sp at 4 and at 0 modulo 8, and each must find its locals of
# `_Alignas(8)` and `_Alignas(16)` aligned, and in the same way passes a
# structure that holds a `long long`, and a `long long`, in slots of 4
# bytes, which each must find aligned to 8. The image is linked with
# clang's runtime library, at -O0, at -O2 and at -O2 with -mlong-calls, and
# runs in the emulator; `main` returns the number of the check that
# failed, or 0.
#
# The objects of GCC are compiled with -g: `llvm-dwarfdump --verify` must
# find no error in them but the one on call sites explained below, and
# after linking `.debug_frame` must hold an entry that starts at each
# function of `gcc.c`.
#
#     sh test/abi/run.sh
#
# The script needs `make` in this directory, `make` in `../asc2-llvm`,
# `../asc2-tcc`, `../asc2-assembler` and `../asc2-tools`.

cd "$(dirname "$0")/../.." || exit 1

GCC=build/install/bin/alm-elf-gcc
LLVM=../asc2-llvm
CLANG="$LLVM/build/bin/clang --target=alm -ffreestanding"
LLD=$LLVM/build/bin/ld.lld
NM=$LLVM/build/bin/llvm-nm
DWARFDUMP=$LLVM/build/bin/llvm-dwarfdump
RT=$LLVM/build/lib/clang/23/lib/alm/libclang_rt.builtins.a
TCC=../asc2-tcc/build/tcc
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace
SRC=test/abi

fail()
{
    echo "FAILED: abi/$1"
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
TMP=$(trap '' HUP INT TERM; mktemp -d "$(pwd)/build/tmp/abi.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1

$ASA -c ../asc2-tests/c/start.s $TMP/start.o > /dev/null || fail start.s
$ASA -c $SRC/asm.s $TMP/asm.o > /dev/null || fail asm.s
$TCC -Wall -Werror -I $SRC -c -o $TMP/tcc.o $SRC/tcc.c || fail tcc.c

for opts in "-O0" "-O2" "-O2 -mlong-calls"; do
    name=$(echo "$opts" | tr -d ' ')
    $GCC $opts -g -Wall -Werror -I $SRC -c -o $TMP/gcc.o $SRC/gcc.c || fail "$name gcc.c"
    $CLANG $opts -g -Wall -Werror -I $SRC -c -o $TMP/clang.o $SRC/clang.c || fail "$name clang.c"
    $LLD -T $LLVM/test/link/firmware.ld -o $TMP/abi.elf $TMP/start.o \
        $TMP/gcc.o $TMP/clang.o $TMP/tcc.o $TMP/asm.o $RT || fail "$name link"
    $ELF2FW $TMP/abi.elf $TMP/abi.bin || fail "$name elf2fw"
    $REFTRACE -q -r -n 50000000 $TMP/abi.bin > $TMP/run.log 2>&1
    status=$?
    if [ $status -ne 0 ]; then
        tail -n 5 $TMP/run.log
        fail "$name (status $status)"
    fi

    # The debugging information of GCC's object, and the frame entry of
    # each of its functions in the image
    # GCC puts the call site of an inlined function in the entry of the
    # inlined subroutine, as DWARF 5 allows; LLVM's verifier wants it in
    # the subprogram and says so of GCC on every target, and no other error
    # passes.
    if ! $DWARFDUMP --verify $TMP/gcc.o > $TMP/verify.log 2>&1; then
        grep '^error: ' $TMP/verify.log | grep -v \
            -e '^error: Call site entry nested within inlined subroutine:$' \
            -e '^error: Aggregated error counts:$' \
            -e '^error: Call site nested entry within inlined subroutine occurred' \
            > $TMP/verify.err
        test ! -s $TMP/verify.err || { cat $TMP/verify.err; fail "$name verify"; }
    fi
    $DWARFDUMP --debug-frame $TMP/abi.elf > $TMP/frame.log 2> $TMP/frame.err || fail "$name debug-frame"
    test ! -s $TMP/frame.err || { cat $TMP/frame.err; fail "$name debug-frame"; }
    grep -q ' FDE ' $TMP/frame.log || fail "$name (.debug_frame is empty)"
    for fn in $($NM --defined-only $TMP/gcc.o | awk '$2 == "T" { print $3 }'); do
        addr=$($NM $TMP/abi.elf | awk -v sym=$fn '$3 == sym { print $1 }')
        grep -q " pc=$addr\.\.\." $TMP/frame.log || fail "$name (no frame entry for $fn at $addr)"
    done
    echo "passed: abi/$name"
done
