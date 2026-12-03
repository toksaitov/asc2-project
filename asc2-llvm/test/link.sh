#!/bin/sh
#
# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# link.sh: the proof of the linker `ld.lld` for Alm.
#
# Usage: test/link.sh, in asc2-llvm after `make`
#
# 1. The C suite of asc2-tests: `make c-suite` there builds the object files
#    with TinyCC and asa, links them with TinyCC and runs them. This script
#    links the same object files with `ld.lld` and `link/firmware.ld`, runs
#    each program on the emulator as the suite does, and compares its output
#    with the output of the same C built for this computer. It also says
#    whether each image equals the one TinyCC linked, byte for byte.
# 2. The probe of the thunks: `link/near.s` at the start of the boot ROM and
#    `link/far.s` 200 KB after it, beyond the reach of a `call`, call each
#    other and jump back through thunks, and the value comes back. `near.s`
#    is assembled by clang, which writes `tail` as a function, the target of
#    the tail call of `far.s`.
# 3. In `link/local.s`, assembled by clang, a `call` reaches a function of
#    its own section 200 KB away through a thunk, called from `link/entry.s`.
# 4. A conditional jump across the same distance (`link/jcc.s`) is reported
#    as out of range, and nothing is linked.
# 5. A `jmp` across the same distance inside a function, to a local label
#    (`link/jmp.s`) or to a global label that is not a function
#    (`link/global.s`), and a far `call` to an address that is not a
#    multiple of 4 bytes (`link/misaligned.s`) are reported, and nothing is
#    linked.
# 6. `-Ttext` and `-Tdata` place the text and the data at their addresses,
#    and `--emit-relocs` keeps a relocation of each kind in the program,
#    against the address of its symbol.
# 7. A `call` and a `jmp` to a weak function that no file defines link and go
#    to the next instruction (`link/weak.s`), and C that tests such a function
#    before it calls it links and runs (`link/weak.c`).
#
# The files it makes are in build/test/link. It prints a line for each check
# and exits with 1 when one has failed.

LLVM=build/bin
TESTS=../asc2-tests
C=$TESTS/build/c
ASA=../asc2-assembler/asa
LIBTCC1=../asc2-tcc/build/libtcc1.a
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace
OUT=build/test/link

# The distance between the two parts of the probe, in bytes: more than the
# 128 KB that a jump reaches, and less than the 256 KB of the boot ROM
FILLER_SIZE=204800

cd "$(dirname "$0")/.." || exit 1

if [ ! -x $LLVM/ld.lld ]; then
    echo "FAILED: $LLVM/ld.lld is not built; run make first"
    exit 1
fi

mkdir -p $OUT
failed=0

# 1. The C suite

if ! make -s -C $TESTS c-suite > $OUT/c-suite.log 2>&1; then
    cat $OUT/c-suite.log
    echo "FAILED: make c-suite in $TESTS"
    exit 1
fi

passed=0
equal=0
for expect in $C/*.expect; do
    test=$(basename $expect .expect)
    objs="$C/$test.o"
    if [ -f $C/${test}_asm.o ]; then
        objs="$objs $C/${test}_asm.o"
    fi
    if ! $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$test.elf \
            $C/start.o $objs $C/out.o $C/console.o $LIBTCC1 ||
       ! $ELF2FW $OUT/$test.elf $OUT/$test.bin; then
        echo "FAILED: c/$test (the link)"
        failed=1
        continue
    fi
    $REFTRACE -q -r -n 50000000 -o $OUT/$test.out $OUT/$test.bin 2> $OUT/$test.log
    status=$?
    if [ $status -ne 0 ]; then
        cat $OUT/$test.log
        echo "FAILED: c/$test (status $status)"
        failed=1
        continue
    fi
    if ! cmp -s $expect $OUT/$test.out; then
        echo "FAILED: c/$test (the output differs; compare $expect and $OUT/$test.out)"
        failed=1
        continue
    fi
    if cmp -s $C/$test.bin $OUT/$test.bin; then
        echo "passed: c/$test, linked by ld.lld (the image equals TinyCC's)"
        equal=$((equal + 1))
    else
        echo "passed: c/$test, linked by ld.lld (the image differs from TinyCC's)"
    fi
    passed=$((passed + 1))
done
echo "c-suite with ld.lld: $passed passed, $equal images equal to TinyCC's"

# 2. The probe of the thunks

head -c $FILLER_SIZE /dev/zero > $OUT/filler.bin
printf '.section .text\n    .incbin "%s"\n' $OUT/filler.bin > $OUT/filler.s
for part in near jcc; do
    $LLVM/clang --target=alm -c -o $OUT/$part.o test/link/$part.s || failed=1
done
for part in far entry; do
    $ASA -c test/link/$part.s $OUT/$part.o || failed=1
done
$ASA -c $OUT/filler.s $OUT/filler.o || failed=1

if $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/thunks.elf \
        $OUT/near.o $OUT/filler.o $OUT/far.o &&
   $ELF2FW $OUT/thunks.elf $OUT/thunks.bin; then
    $REFTRACE -q -n 1000 $OUT/thunks.bin > $OUT/thunks.log 2>&1
    status=$?
    $LLVM/llvm-nm -n $OUT/thunks.elf > $OUT/thunks.nm
    thunks=$(grep -c ' __AlmLongThunk_' $OUT/thunks.nm)

    # The thunk of `far` is `li far r3`, `lih far r3` and `jmp r3`: the
    # words 0xLLLL0390, 0xHHHH0391 and 0x00003030, where HHHHLLLL is the
    # address of `far`. In the image, the text follows a 12-byte header.
    far=$(grep ' T far$' $OUT/thunks.nm | cut -c 1-8)
    thunk=$(grep ' t __AlmLongThunk_far$' $OUT/thunks.nm | cut -c 1-8)
    expected="$(echo $far | cut -c 5-8)0390 $(echo $far | cut -c 1-4)0391 00003030"
    words=$(od -A n -t x4 -j $((0x$thunk - 0x80800000 + 12)) -N 12 $OUT/thunks.bin | xargs)

    if [ $status -eq 0 ] && [ $thunks -eq 3 ] && [ "$words" = "$expected" ]; then
        echo "passed: the probe of the thunks returns 0x1234 through $thunks thunks:"
        grep ' __AlmLongThunk_' $OUT/thunks.nm
        echo "the thunk of far at 0x$thunk: $words (li 0x$far r3, lih 0x$far r3, jmp r3)"
    else
        cat $OUT/thunks.log
        echo "FAILED: the probe of the thunks (status $status, $thunks thunks, words $words, expected $expected)"
        failed=1
    fi
else
    echo "FAILED: the probe of the thunks (the link)"
    failed=1
fi

# 3. A call out of range within one section

if $LLVM/clang --target=alm -c test/link/local.s -o $OUT/local.o &&
   $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/local.elf \
        $OUT/entry.o $OUT/local.o &&
   $ELF2FW $OUT/local.elf $OUT/local.bin; then
    $REFTRACE -q -n 1000 $OUT/local.bin > $OUT/local.log 2>&1
    status=$?
    if [ $status -eq 0 ] &&
       $LLVM/llvm-nm $OUT/local.elf | grep -q ' __AlmLongThunk__far$'; then
        echo "passed: a call to a function 200 KB away in its own section returns 0x1234 through a thunk"
    else
        cat $OUT/local.log
        echo "FAILED: a call out of range within one section (status $status)"
        failed=1
    fi
else
    echo "FAILED: a call out of range within one section (the assembly or the link)"
    failed=1
fi

# 4. A conditional jump out of range

if $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/jcc.elf \
        $OUT/jcc.o $OUT/filler.o $OUT/far.o 2> $OUT/jcc.log; then
    echo "FAILED: a conditional jump out of range was linked"
    failed=1
elif grep -q 'out of range: the conditional jump to far' $OUT/jcc.log &&
     [ $(grep -c 'out of range' $OUT/jcc.log) -eq 1 ]; then
    echo "passed: a conditional jump out of range is reported:"
    cat $OUT/jcc.log
else
    cat $OUT/jcc.log
    echo "FAILED: a conditional jump out of range (another error)"
    failed=1
fi

# 5. A jump inside a function and a misaligned call out of range

# refused PART WHAT MESSAGE: link/PART.s, assembled by clang, must not link,
# and the linker must print MESSAGE.
refused() {
    if ! $LLVM/clang --target=alm -c -o $OUT/$1.o test/link/$1.s; then
        echo "FAILED: $2 (the assembly)"
        failed=1
    elif $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$1.elf \
            $OUT/$1.o 2> $OUT/$1.log; then
        echo "FAILED: $2 was linked"
        failed=1
    elif grep -q "$3" $OUT/$1.log; then
        echo "passed: $2 is reported:"
        cat $OUT/$1.log
    else
        cat $OUT/$1.log
        echo "FAILED: $2 (another error)"
        failed=1
    fi
}

refused jmp "a jmp out of range inside a function" \
    "the jump to _back is more than 32767 instructions away"
refused global "a jmp out of range to a global label that is not a function" \
    "the jump to _back is more than 32767 instructions away"
refused misaligned "a far call to a misaligned address" \
    "is not aligned to 4 bytes"

# 6. -Ttext, -Tdata and --emit-relocs

test=calls
objs="$C/$test.o $C/${test}_asm.o"
if $LLVM/ld.lld -Ttext=0x80800000 -Tdata=0x80001000 -o $OUT/ttext.elf \
        $C/start.o $objs $C/out.o $C/console.o $LIBTCC1 &&
   $LLVM/llvm-readelf -S $OUT/ttext.elf | grep -q ' \.text  *PROGBITS  *80800000 ' &&
   $LLVM/llvm-readelf -S $OUT/ttext.elf | grep -q ' \.data  *PROGBITS  *80001000 '; then
    echo "passed: -Ttext and -Tdata place .text at 0x80800000 and .data at 0x80001000"
else
    echo "FAILED: -Ttext and -Tdata"
    failed=1
fi

if $LLVM/ld.lld -T test/link/firmware.ld --emit-relocs -o $OUT/relocs.elf \
        $C/start.o $objs $C/out.o $C/console.o $LIBTCC1 &&
   $ELF2FW $OUT/relocs.elf $OUT/relocs.bin &&
   cmp -s $OUT/$test.bin $OUT/relocs.bin; then
    # A relocation of each kind that c/calls makes, each against its symbol:
    # the value that llvm-readelf prints must be the symbol's address.
    $LLVM/llvm-readelf -r $OUT/relocs.elf > $OUT/relocs.txt
    $LLVM/llvm-nm $OUT/relocs.elf > $OUT/relocs.nm
    missing=
    for kind in R_ALM_REL16:fib R_ALM_LO16:asm_number R_ALM_HI16:asm_number R_ALM_32:add; do
        sym=${kind#*:}
        kind=${kind%%:*}
        addr=$(grep " $sym\$" $OUT/relocs.nm | cut -c 1-8)
        if ! grep -q " $kind  *$addr  *$sym + 0\$" $OUT/relocs.txt; then
            missing="$missing $kind:$sym"
        fi
    done
    if [ -z "$missing" ]; then
        count=$(grep -c ' R_ALM_' $OUT/relocs.txt)
        echo "passed: --emit-relocs keeps $count relocations of c/$test, R_ALM_REL16 against fib, R_ALM_LO16 and R_ALM_HI16 against asm_number and R_ALM_32 against add, and the same image"
    else
        echo "FAILED: --emit-relocs (no relocation$missing)"
        failed=1
    fi
else
    echo "FAILED: --emit-relocs (the link or the image)"
    failed=1
fi

# 7. A call to an undefined weak function

if $LLVM/clang --target=alm -c -o $OUT/weak.o test/link/weak.s &&
   $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/weak.elf $OUT/weak.o &&
   $ELF2FW $OUT/weak.elf $OUT/weak.bin &&
   $REFTRACE -q -n 1000 $OUT/weak.bin > $OUT/weak.log 2>&1; then
    echo "passed: a call and a jmp to an undefined weak function go to the next instruction"
else
    cat $OUT/weak.log 2> /dev/null
    echo "FAILED: a call and a jmp to an undefined weak function (link/weak.s)"
    failed=1
fi

for opt in -O0 -O2; do
    if $LLVM/clang --target=alm $opt -c -o $OUT/weak$opt.o test/link/weak.c &&
       $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/weak$opt.elf \
            $C/start.o $OUT/weak$opt.o $C/out.o $C/console.o $LIBTCC1 &&
       $ELF2FW $OUT/weak$opt.elf $OUT/weak$opt.bin &&
       $REFTRACE -q -n 100000 $OUT/weak$opt.bin > $OUT/weak$opt.log 2>&1; then
        echo "passed: link/weak.c at $opt tests the weak function and does not call it"
    else
        cat $OUT/weak$opt.log 2> /dev/null
        echo "FAILED: link/weak.c at $opt"
        failed=1
    fi
done

exit $failed
