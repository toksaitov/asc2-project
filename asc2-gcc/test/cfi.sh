#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# Checks the call frame information of alm-elf-gcc against a trace.
#
# The programs of the C suite of asc2-tests, and large.c (a frame beyond a
# 16-bit displacement) and alloca.c of `../asc2-llvm/test/cfi`, are compiled
# at -O0 and at -O2 with -g, linked by `ld.lld` with libgcc, and run on the
# emulator. The image must equal the one built without -g, the output the
# expected one of `make gcc-c-suite` (or the program returns 0, for the two
# of asc2-llvm), and `unwind.py` of asc2-llvm must find no difference: at
# every traced instruction of a function with an FDE, prologue and epilogue
# included, the CFA, the return address and each saved register must be
# where the call frame information says. A traced instruction of a function
# of libgcc must lie in an FDE, and some must be traced.
#
# Before them, every member of libgcc with code must hold its call frame
# information in `.debug_frame`, where `unwind.py` and a debugger read it,
# and none in `.eh_frame`.
#
#     sh test/cfi.sh
#
# The script needs `make` in this directory, `make` and `ninja -C build
# llvm-dwarfdump` in `../asc2-llvm`, and `make gcc-c-suite` in
# `../asc2-tests`, which it runs. It prints a line for each check and exits
# with 1 when one has failed.

cd "$(dirname "$0")/.." || exit 1

GCC=build/install/bin/alm-elf-gcc
LLVM=../asc2-llvm
LINK=$LLVM/test/link/firmware.ld
UNWIND=$LLVM/test/cfi/unwind.py
CSUITE=../asc2-tests
C=$CSUITE/build/gcc/c
C_TESTS="calls types varargs ops structs fixed llong mem"
OWN="large alloca"
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace

# The longest run of a program, in instructions
MAX_RETIRED=50000000

# The scratch of this run, a directory of its own under build/tmp, which
# the script removes on every exit. A signal while mktemp runs is held
# until the shell has the path to remove.
mkdir -p build/tmp || exit 1
TMP=
held=
trap '[ -z "$TMP" ] || rm -rf "$TMP"' EXIT
trap 'held=1' HUP INT TERM
TMP=$(trap '' HUP INT TERM; mktemp -d "$(pwd)/build/tmp/cfi.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1

for tool in ld.lld llvm-dwarfdump llvm-nm llvm-objdump; do
    if [ ! -x $LLVM/build/bin/$tool ]; then
        echo "FAILED: cfi ($LLVM/build/bin/$tool is not built)"
        exit 1
    fi
done
LIBGCC=$($GCC -print-libgcc-file-name)
if [ ! -f "$LIBGCC" ]; then
    echo "FAILED: cfi (libgcc is not installed; run make)"
    exit 1
fi
if ! make -s -C $CSUITE gcc-c-suite > $TMP/c-suite.log 2>&1; then
    tail -n 20 $TMP/c-suite.log
    echo "FAILED: cfi (make gcc-c-suite in $CSUITE)"
    exit 1
fi

# The functions of libgcc, for `unwind.py --runtime`
if ! $LLVM/build/bin/llvm-nm --defined-only $LIBGCC > $TMP/libgcc.nm; then
    echo "FAILED: cfi (llvm-nm of libgcc)"
    exit 1
fi
awk '$2 == "T" || $2 == "t" { print $3 }' $TMP/libgcc.nm | sort -u > $TMP/libgcc.names
if [ ! -s $TMP/libgcc.names ]; then
    echo "FAILED: cfi (no function in libgcc)"
    exit 1
fi

failed=0
count=0
runtime=0

# The sections of each member of libgcc
if ! $LLVM/build/bin/llvm-objdump -h $LIBGCC > $TMP/libgcc.h; then
    echo "FAILED: cfi (llvm-objdump of libgcc)"
    exit 1
fi
missing=$(awk '
    /file format/ { member = $1; sub(/^.*\(/, "", member); sub(/\):$/, "", member) }
    $5 == "TEXT" && $3 !~ /^0+$/ { code[member] = 1 }
    $2 == ".debug_frame" { frame[member] = 1 }
    $2 == ".eh_frame" { code[member] = 1; eh[member] = 1 }
    END { for (m in code) if (!(m in frame) || (m in eh)) print m }' $TMP/libgcc.h | sort)
if [ -n "$missing" ]; then
    echo "FAILED: cfi libgcc (no .debug_frame, or an .eh_frame, in" $missing")"
    failed=1
else
    echo "passed: cfi libgcc, $(grep -c 'file format' $TMP/libgcc.h) members, each with code in .debug_frame"
    count=$((count + 1))
fi

# source_of TEST: the C file of a program
source_of()
{
    case " $OWN " in
    *" $1 "*) echo $LLVM/test/cfi/$1.c ;;
    *) echo $CSUITE/c/$1.c ;;
    esac
}

# build TEST NAME OPTIONS...: compile, link and convert a program. The
# shell has no local variables, so the function sets none of the loop's.
build()
{
    objs="$TMP/$2.o"
    if [ -f $C/${1}_asm.o ]; then
        objs="$objs $C/${1}_asm.o"
    fi
    src=$(source_of $1)
    out=$TMP/$2
    shift 2
    $GCC "$@" -ffreestanding -fno-isolate-erroneous-paths-dereference -I$CSUITE/c \
            -c $src -o $out.o 2> $out.cc.log &&
        $LLVM/build/bin/ld.lld -T $LINK -o $out.elf $C/start.o $objs \
            $C/out.o $C/console.o $LIBGCC 2> $out.ld.log &&
        $ELF2FW $out.elf $out.bin > /dev/null
}

for test in $C_TESTS $OWN; do
    for level in -O0 -O2; do
        name=$test$level
        if ! build $test $name $level || ! build $test $name-g $level -g; then
            cat $TMP/$name.cc.log $TMP/$name.ld.log $TMP/$name-g.cc.log \
                $TMP/$name-g.ld.log 2> /dev/null
            echo "FAILED: cfi $test at $level (the build)"
            failed=1
            continue
        fi
        name=$name-g
        if ! cmp -s $TMP/$test$level.bin $TMP/$name.bin; then
            echo "FAILED: cfi $test at $level (the image differs from the build without -g)"
            failed=1
            continue
        fi
        { $REFTRACE -n $MAX_RETIRED -o $TMP/$name.out $TMP/$name.bin 2> $TMP/$name.log
          echo $? > $TMP/status; } |
            python3 $UNWIND --bin $LLVM/build/bin --runtime $TMP/libgcc.names \
                $TMP/$name.elf - > $TMP/$name.unwind
        unwound=$?
        status=$(cat $TMP/status)
        case " $OWN " in
        *" $test "*) output=0 ;;
        *) output=$(cmp -s $C/$test.expect $TMP/$name.out && echo 0 || echo 1) ;;
        esac
        if [ $status -ne 0 ] || [ $output -ne 0 ]; then
            tail -n 5 $TMP/$name.log
            echo "FAILED: cfi $test at $level on the emulator (status $status, output $output)"
            failed=1
        elif [ $unwound -ne 0 ]; then
            sed '$d' $TMP/$name.unwind | head -10
            echo "FAILED: cfi $test at $level ($(tail -n 1 $TMP/$name.unwind | sed 's/^unwind: [^:]*: //'))"
            failed=1
        else
            echo "passed: cfi $test at $level, $(tail -n 1 $TMP/$name.unwind | sed 's/^unwind: [^:]*: //')"
            count=$((count + 1))
            helpers=$(sed -n 's/.* \([0-9]*\) of the runtime, .*/\1/p' $TMP/$name.unwind)
            runtime=$((runtime + ${helpers:-0}))
        fi
    done
done

if [ $failed -eq 0 ] && [ $runtime -eq 0 ]; then
    echo "FAILED: cfi (no program ran a function of libgcc)"
    failed=1
fi
if [ $failed -eq 0 ]; then
    echo "cfi: $count checks passed"
fi
exit $failed
