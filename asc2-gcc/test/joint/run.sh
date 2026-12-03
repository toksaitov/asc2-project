#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# Checks code of alm-elf-gcc and of clang in one image, at -O2 and under
# -mlong-calls, on the emulator.
#
# `gcc.c` is compiled by alm-elf-gcc and `clang.c` by clang, and `pad.s`
# puts 144 KB of code between the two, so that no call from one to the
# other, and none from GCC's code to libgcc, reaches by name. The driver of
# GCC links the image and adds libgcc after `clang.c`, whose helpers the
# code of both compilers calls. One member of libgcc, `_fixdfdi.o`, is
# taken out of the archive and placed before the padding: `__fixdfdi`,
# which converts `big_d` of `helpers.h`, calls `__fixunsdfdi` and `__ltdf2`
# of the members that stay after it, so libgcc's own calls cross the
# padding too. The image must hold no thunk of `ld.lld`: every call that is
# far loads its address. `gcc.c` also compares values that live in a frame
# of more than 64 KB, which the compare loads through addresses computed
# with add, an instruction that sets the flags. main returns 0 when every
# check passes.
#
#     sh test/joint/run.sh
#
# The script needs `make` in this directory, `make` in `../asc2-llvm`, and
# `make` in `../asc2-assembler` and `../asc2-tools`.

cd "$(dirname "$0")/../.." || exit 1

GCC=build/install/bin/alm-elf-gcc
LLVM=../asc2-llvm
CLANG="$LLVM/build/bin/clang --target=alm -ffreestanding"
NM=$LLVM/build/bin/llvm-nm
AR=$LLVM/build/bin/llvm-ar
LINK=$LLVM/test/link/firmware.ld
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace
SRC=test/joint

# The longest run of the program, in instructions
MAX_RETIRED=50000000

fail()
{
    echo "FAILED: joint ($1)"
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
TMP=$(trap '' HUP INT TERM; mktemp -d "$(pwd)/build/tmp/joint.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1

$ASA -c ../asc2-tests/c/start.s $TMP/start.o > /dev/null || fail start.s
$GCC -O2 -mlong-calls -ffreestanding -Wall -Werror -c -o $TMP/gcc.o $SRC/gcc.c || fail gcc.c
$CLANG -O2 -mlong-calls -Wall -Werror -c -o $TMP/clang.o $SRC/clang.c || fail clang.c
$GCC -c -o $TMP/pad.o $SRC/pad.s || fail pad.s
$AR x --output=$TMP $($GCC -print-libgcc-file-name) _fixdfdi.o || fail "_fixdfdi.o of libgcc"

# The driver adds libgcc after the objects
$GCC -T $LINK -o $TMP/joint.elf $TMP/start.o $TMP/gcc.o $TMP/_fixdfdi.o $TMP/pad.o \
    $TMP/clang.o || fail link
$NM $TMP/joint.elf > $TMP/joint.nm || fail "llvm-nm"

# address SYMBOL: the address of SYMBOL in the image, in hex
address()
{
    awk -v sym=$1 '$3 == sym { print $1 }' $TMP/joint.nm
}

caller=$(address __fixdfdi)
pad=$(address pad)
callee=$(address __fixunsdfdi)
if [ -z "$caller" ] || [ -z "$pad" ] || [ -z "$callee" ] ||
   [ $((0x$caller < 0x$pad && 0x$pad < 0x$callee)) -ne 1 ]; then
    fail "__fixdfdi at '$caller' and __fixunsdfdi at '$callee' are not on both sides of pad at '$pad'"
fi
thunks=$(grep __AlmLongThunk_ $TMP/joint.nm)
if [ -n "$thunks" ]; then
    echo "$thunks"
    fail "a call by name farther than it reaches"
fi

$ELF2FW $TMP/joint.elf $TMP/joint.bin || fail elf2fw
$REFTRACE -q -r -n $MAX_RETIRED $TMP/joint.bin > $TMP/run.log 2>&1
status=$?
if [ $status -ne 0 ]; then
    tail -n 5 $TMP/run.log
    fail "status $status"
fi
echo "passed: joint"
