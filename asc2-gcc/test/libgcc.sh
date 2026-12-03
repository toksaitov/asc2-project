#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# Checks libgcc on the emulator, against the runtime library of clang and
# against this computer.
#
# Three programs run, each built by clang at -O2 and linked by `ld.lld`
# with the runtime library of `../asc2-llvm`, and by alm-elf-gcc at -O0 and
# at -O2. Each object of GCC is linked twice: by the driver, which adds
# libgcc by itself, and by `ld.lld` with the archive that
# `-print-libgcc-file-name` names. The output of each run must equal the
# one expected byte for byte.
#
# * `test/libgcc/integer.c` divides, multiplies, shifts and counts bits on
#   32-bit and 64-bit numbers with the operators and builtins of C, so that
#   each compiler calls the helpers it chooses. The output of clang is the
#   one expected. The program leaves out what C leaves undefined, and its
#   build for this computer with `-fsanitize=undefined` must run to its end.
# * `../asc2-llvm/test/lib/integer.c` calls the integer helpers and the
#   functions of memory by their names, division by zero and the smallest
#   number divided by -1 included. Both runtimes compile the same files of
#   `../asc2-llvm/lib/` for them, so the output expected is that of the
#   program built for this computer with `integer_host.c`, which computes
#   each result with the operators of C and writes out the two cases C
#   leaves undefined. The run of clang must equal it as well.
# * `../asc2-llvm/test/lib/float.c` computes on `float` and `double`, with
#   zero of both signs, denormals, infinities, a NaN and results that must
#   be rounded. libgcc's functions are those of soft-fp, clang's those of
#   compiler-rt, and the output of clang is the one expected.
#
#     sh test/libgcc.sh
#
# The script needs `make` in this directory, `make` in `../asc2-llvm`, and
# `make` in `../asc2-assembler` and `../asc2-tools`.

cd "$(dirname "$0")/.." || exit 1

GCC=build/install/bin/alm-elf-gcc
LLVM=../asc2-llvm
RT=$LLVM/build/lib/clang/23/lib/alm/libclang_rt.builtins.a
LINK=$LLVM/test/link/firmware.ld
TESTS=../asc2-tests
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace

# The longest run of a program, in instructions
MAX_RETIRED=50000000

fail()
{
    echo "FAILED: libgcc ($1)"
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
TMP=$(trap '' HUP INT TERM; mktemp -d "$(pwd)/build/tmp/libgcc.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1

[ -f $RT ] || fail "$RT is not built; run make in $LLVM"
LIBGCC=$($GCC -print-libgcc-file-name)
[ -f "$LIBGCC" ] || fail "libgcc is not installed; run make"

# Runs the image $1.bin and leaves its output in $1.out.
run()
{
    $ELF2FW $1.elf $1.bin || fail "$1 elf2fw"
    $REFTRACE -q -r -n $MAX_RETIRED -o $1.out $1.bin 2> $1.log || fail "$1 run"
}

# The first instructions and the console of the C suite
$ASA -c $TESTS/c/start.s $TMP/start.o > /dev/null || fail start.s
$ASA -c $TESTS/c/console.s $TMP/console.o > /dev/null || fail console.s

# check NAME SOURCE [EXPECT]: builds SOURCE with clang and with GCC and
# compares the output of each run with EXPECT, or with clang's when EXPECT
# is not given.
check()
{
    name=$1
    src=$2

    out=$TMP/$name-clang
    for file in $src $TESTS/c/out.c; do
        $LLVM/build/bin/clang --target=alm -O2 -ffreestanding -Wall -Werror -I $TESTS/c \
            -c -o $out-$(basename $file .c).o $file || fail "$name clang"
    done
    $LLVM/build/bin/ld.lld -T $LINK -o $out.elf $TMP/start.o $out-$(basename $src .c).o \
        $out-out.o $TMP/console.o $RT || fail "$name clang link"
    run $out
    expect=${3:-$out.out}
    runs="clang"

    for level in -O0 -O2; do
        out=$TMP/$name-gcc$level
        for file in $src $TESTS/c/out.c; do
            $GCC $level -ffreestanding -Wall -Werror -I $TESTS/c \
                -c -o $out-$(basename $file .c).o $file || fail "$name gcc $level"
        done

        # The driver adds libgcc after the objects
        $GCC -T $LINK -o $out-driver.elf $TMP/start.o $out-$(basename $src .c).o \
            $out-out.o $TMP/console.o || fail "$name gcc $level driver link"
        run $out-driver

        # The archive named on the command line of the linker
        $LLVM/build/bin/ld.lld -T $LINK -o $out-named.elf $TMP/start.o \
            $out-$(basename $src .c).o $out-out.o $TMP/console.o $LIBGCC ||
            fail "$name gcc $level named link"
        run $out-named
        runs="$runs gcc$level-driver gcc$level-named"
    done

    for how in $runs; do
        if ! cmp -s $expect $TMP/$name-$how.out; then
            diff $expect $TMP/$name-$how.out | head -20
            fail "$name $how"
        fi
    done
    echo "passed: libgcc/$name ($(wc -l < $expect) lines, $(echo $runs | wc -w) runs)"
}

# The operators and builtins of C, and the same program on this computer
# with the checks of the sanitizer, which stops it at the first operation
# that C leaves undefined. The shifts that it calls by name are those of
# `integer_host.c`.
check integer test/libgcc/integer.c
cc -std=c11 -O0 -fsanitize=undefined -fno-sanitize-recover=all -Wall -Wextra -I $TESTS/c \
    -o $TMP/integer.host test/libgcc/integer.c $LLVM/test/lib/integer_host.c \
    $TESTS/c/out.c $TESTS/c/host.c || fail "integer host"
$TMP/integer.host > /dev/null || fail "integer host run (undefined behaviour)"
echo "passed: libgcc/integer on this computer with -fsanitize=undefined"

# The helpers called by their names, against this computer
cc -std=c11 -O0 -fwrapv -fno-strict-aliasing -Wall -Wextra -I $TESTS/c -o $TMP/helpers.host \
    $LLVM/test/lib/integer.c $LLVM/test/lib/integer_host.c $TESTS/c/out.c $TESTS/c/host.c ||
    fail "helpers host"
$TMP/helpers.host > $TMP/helpers.expect || fail "helpers host run"
check helpers $LLVM/test/lib/integer.c $TMP/helpers.expect

# Floating point
check float $LLVM/test/lib/float.c
