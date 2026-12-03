#!/bin/sh
#
# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# asm.sh: the proof of the assembler of clang for Alm.
#
# Usage: test/asm.sh, in asc2-llvm after `make`
#
# 1. Every program of asc2-tests/asm, assembled by `clang --target=alm -c`
#    and by `asa -c`, gives the same object file: the same sections that
#    hold bytes, with their types, flags, sizes, alignments and bytes; the
#    same symbols, with their values, sizes, types, bindings and sections;
#    and the same relocations, with their offsets, types, symbols and
#    addends, all as `llvm-readelf` prints them. A section is named and not
#    numbered, since the two order the sections otherwise, and the symbols
#    are compared in the order of their names.
# 2. The object of clang, linked by `ld.lld` with `link/firmware.ld`, gives
#    the image that `asa` writes for the program, byte for byte.
# 3. `llvm-objdump -d` of each object prints its instructions back: the
#    printed lines, assembled again, give the bytes of the text. A jump is
#    printed with the address of its target and assembled again with its
#    distance. A word printed as `<unknown>` must be one that the source
#    writes with `.long` in its text and that the CPU refuses, as
#    `cpu_decode` of the emulator decides, so that a valid instruction the
#    disassembler refuses is not taken for such a word.
# 4. `asm/generic.s`: the parts of LLVM's syntax that the kernel's `.S` files
#    use beside the syntax of `asa`, and numbers in parentheses as the C
#    preprocessor leaves them.
# 5. `asm/regnames.c` has globals named `fp`, `sp`, `lr` and `r0`. Its
#    assembly, with the names in quotes, `asm/regnames.s`, is linked with the
#    start and the output of the C suite of asc2-tests, runs on the emulator
#    and prints what the C file prints on this computer. A label named like
#    a register without the quotes is refused. The assembly that `clang -S`
#    gives for the C file must do the same.
# 6. The places of instructions: padding in the text is `nop` words, which
#    a program may run through, and padding in data stays zeros; an
#    instruction at an offset that is not a multiple of 4 bytes is refused,
#    as `asa` refuses it; and a `jmp` too far for its distance within its
#    section is refused, to a local label or to a global one that is not a
#    function, since the linker adds no thunk for a jump inside a function.
#    A `jmp` as far to the start of a function, a tail call, is left to a
#    relocation for the linker's thunk.
#
# The files it makes are in build/test/asm. It prints a line for each check
# and exits with 1 when one has failed.

LLVM=build/bin
TESTS=../asc2-tests
C=$TESTS/build/c
ASA=../asc2-assembler/asa
LIBTCC1=../asc2-tcc/build/libtcc1.a
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace
EMULATED=../asc2-emulated
OUT=build/test/asm

cd "$(dirname "$0")/.." || exit 1

for tool in clang ld.lld llvm-mc llvm-objcopy llvm-objdump llvm-readelf; do
    if [ ! -x $LLVM/$tool ]; then
        echo "FAILED: $LLVM/$tool is not built; run make first"
        exit 1
    fi
done

rm -rf $OUT
mkdir -p $OUT
failed=0

# The C suite builds TinyCC, its library, the converter of images and the
# emulator, and the objects of the start and of the output of a C test.
if ! make -s -C $TESTS c-suite > $OUT/c-suite.log 2>&1; then
    cat $OUT/c-suite.log
    echo "FAILED: make c-suite in $TESTS"
    exit 1
fi

# The decoder of the emulator tells which of the words that llvm-objdump
# refuses the CPU takes for an instruction.
if ! cc -I$EMULATED -o $OUT/decode test/asm/decode.c 2> $OUT/decode.log; then
    cat $OUT/decode.log
    echo "FAILED: test/asm/decode.c does not compile"
    exit 1
fi

# describe OBJECT: a line for each section that holds bytes, each symbol and
# each relocation, sorted, and then the bytes of each section.
describe() {
    $LLVM/llvm-readelf -W -S -r -s "$1" | awk '
        /^  \[ *[0-9]+\]/ {
            number = substr($0, index($0, "[") + 1, index($0, "]") - index($0, "[") - 1) + 0
            n = split(substr($0, index($0, "]") + 1), field, " ")
            if (field[1] == "NULL")
                next
            name[number] = field[1]
            flags = n == 10 ? field[7] : "-"
            if ((field[2] == "PROGBITS" || field[2] == "NOBITS") && field[5] !~ /^0+$/)
                print "section " field[1] " " field[2] " size " field[5] " flags " flags " align " field[n]
            next
        }
        /^Relocation section/ {
            split($0, quoted, "\047")
            relocs = quoted[2]
            symbols = 0
            next
        }
        /^Symbol table/ {
            relocs = ""
            symbols = 1
            next
        }
        relocs != "" && $1 ~ /^[0-9a-f]+$/ && NF >= 5 {
            print "relocation " relocs " " $1 " " $3 " " $5 " " $6 " " $7
            next
        }
        symbols && $1 ~ /^[0-9]+:$/ && $1 != "0:" {
            section = $7 ~ /^[0-9]+$/ ? name[$7] : $7
            print "symbol " $8 " value " $2 " size " $3 " " $4 " " $5 " " $6 " " section
        }
    ' | LC_ALL=C sort
    for section in $($LLVM/llvm-readelf -W -S "$1" | awk '
            / PROGBITS / {
                split(substr($0, index($0, "]") + 1), field, " ")
                if (field[5] !~ /^0+$/)
                    print field[1]
            }' | LC_ALL=C sort); do
        echo "bytes of $section:"
        $LLVM/llvm-readelf -x $section "$1" 2> /dev/null | grep '^ *0x'
    done
}

# reassemble OBJECT WORDS: the lines that `llvm-objdump -d` prints for the
# object, in a form that `llvm-mc` assembles again. A jump or a call to an
# address becomes one to the distance; a word that is no instruction becomes
# bytes, and its value, in eight hexadecimal digits, a line of the file WORDS.
reassemble() {
    : > "$2"
    $LLVM/llvm-objdump -d "$1" | awk -F '\t' -v words="$2" '
        function hex(text,    value, i) {
            text = tolower(text)
            sub(/^0x/, "", text)
            value = 0
            for (i = 1; i <= length(text); i++)
                value = value * 16 + index("0123456789abcdef", substr(text, i, 1)) - 1
            return value
        }
        /^ *[0-9a-f]+: / {
            split($1, head, ":")
            gsub(/ /, "", head[1])
            address = hex(head[1])
            n = split(head[2], raw, " ")
            mnemonic = $2
            operands = $3
            sub(/ *<.*>$/, "", operands)
            if (mnemonic == "" || mnemonic == "<unknown>") {
                line = ".byte 0x" raw[1]
                word = raw[1]
                for (i = 2; i <= n; i++) {
                    line = line ", 0x" raw[i]
                    word = raw[i] word
                }
                print line
                print word > words
            } else if ((mnemonic ~ /^j/ || mnemonic == "call") && operands ~ /^0x/) {
                print mnemonic " " (hex(operands) - address)
            } else if (operands == "") {
                print mnemonic
            } else {
                print mnemonic " " operands
            }
        }
    '
}

# text OBJECT FILE: the bytes of the text of the object into the file.
text() {
    $LLVM/llvm-objcopy -O binary --only-section=.text "$1" "$2"
}

# longs SOURCE: the numbers that the source writes with `.long` in a section
# of text, each in eight hexadecimal digits on a line.
longs() {
    awk '
        $1 == ".section" { text = $2 ~ /^\.text/ }
        $1 == ".text" { text = 1 }
        $1 == ".data" { text = 0 }
        text && $1 == ".long" {
            for (i = 2; i <= NF; i++) {
                value = tolower($i)
                sub(/,$/, "", value)
                if (value !~ /^0x[0-9a-f]+$/)
                    continue
                value = substr(value, 3)
                while (length(value) < 8)
                    value = "0" value
                print value
            }
        }
    ' text=1 "$1"
}

# 1, 2 and 3. The programs of asc2-tests

programs=0
objects=0
images=0
listings=0
lines=0
refused=0
for source in $TESTS/asm/*.s; do
    test=$(basename $source .s)
    programs=$((programs + 1))

    if ! $ASA -c $source $OUT/$test.asa.o 2> $OUT/$test.log ||
       ! $ASA $source $OUT/$test.asa.bin 2>> $OUT/$test.log; then
        cat $OUT/$test.log
        echo "FAILED: asm/$test (asa refuses it)"
        failed=1
        continue
    fi
    if ! $LLVM/clang --target=alm -c -o $OUT/$test.o $source 2>> $OUT/$test.log; then
        cat $OUT/$test.log
        echo "FAILED: asm/$test (clang refuses it)"
        failed=1
        continue
    fi

    describe $OUT/$test.asa.o > $OUT/$test.asa.txt
    describe $OUT/$test.o > $OUT/$test.txt
    if cmp -s $OUT/$test.asa.txt $OUT/$test.txt; then
        objects=$((objects + 1))
    else
        diff $OUT/$test.asa.txt $OUT/$test.txt | head -20
        echo "FAILED: asm/$test (the object differs from that of asa; compare $OUT/$test.asa.txt and $OUT/$test.txt)"
        failed=1
    fi

    if $LLVM/ld.lld -e 0x80800000 -T test/link/firmware.ld -o $OUT/$test.elf $OUT/$test.o 2>> $OUT/$test.log &&
       $ELF2FW $OUT/$test.elf $OUT/$test.bin > /dev/null 2>> $OUT/$test.log &&
       cmp -s $OUT/$test.asa.bin $OUT/$test.bin; then
        images=$((images + 1))
    else
        cat $OUT/$test.log
        echo "FAILED: asm/$test (the image differs from that of asa; compare $OUT/$test.asa.bin and $OUT/$test.bin)"
        failed=1
    fi

    reassemble $OUT/$test.o $OUT/$test.words > $OUT/$test.dis.s
    longs $source > $OUT/$test.longs
    $OUT/decode < $OUT/$test.words > $OUT/$test.taken
    grep -vxFf $OUT/$test.longs $OUT/$test.words > $OUT/$test.unwritten
    if [ -s $OUT/$test.taken ]; then
        echo "FAILED: asm/$test (llvm-objdump refuses words that the CPU takes: $(cat $OUT/$test.taken | tr '\n' ' ')see $OUT/$test.dis.s)"
        failed=1
    elif [ -s $OUT/$test.unwritten ]; then
        echo "FAILED: asm/$test (llvm-objdump refuses words that the source does not write with .long: $(cat $OUT/$test.unwritten | tr '\n' ' ')see $OUT/$test.dis.s)"
        failed=1
    elif $LLVM/llvm-mc -triple=alm -filetype=obj -o $OUT/$test.dis.o $OUT/$test.dis.s 2>> $OUT/$test.log &&
       text $OUT/$test.o $OUT/$test.text && text $OUT/$test.dis.o $OUT/$test.dis.text &&
       cmp -s $OUT/$test.text $OUT/$test.dis.text; then
        listings=$((listings + 1))
        lines=$((lines + $(wc -l < $OUT/$test.dis.s)))
        refused=$((refused + $(wc -l < $OUT/$test.words)))
    else
        cat $OUT/$test.log
        echo "FAILED: asm/$test (llvm-objdump does not print the text back; see $OUT/$test.dis.s)"
        failed=1
    fi
done
echo "asm: $programs programs; $objects objects equal to those of asa; $images images equal to those of asa; $listings listings of llvm-objdump assembled back to the same text, $lines lines, $refused of them words that the CPU refuses"

# 4. The syntax of LLVM beside that of asa

describe_generic() {
    if ! $LLVM/clang --target=alm -c -o $OUT/generic.o test/asm/generic.s 2> $OUT/generic.log; then
        cat $OUT/generic.log
        return 1
    fi
    describe $OUT/generic.o > $OUT/generic.txt
    reassemble $OUT/generic.o $OUT/generic.words > $OUT/generic.dis.s
    for line in \
        'section .text.boot PROGBITS size 000028 flags AX align 4' \
        'section .rodata PROGBITS size 000008 flags A align 16' \
        'symbol boot value 00000000 size 0 NOTYPE GLOBAL DEFAULT .text.boot' \
        'symbol spare value 00000020 size 0 NOTYPE WEAK DEFAULT .text.boot' \
        'relocation .rela.text.boot 00000018 R_ALM_REL16 spare + 0' \
        'relocation .rela.rodata 00000000 R_ALM_32 boot + 0' \
        'relocation .rela.rodata 00000004 R_ALM_32 spare + 0'; do
        if ! grep -qxF "$line" $OUT/generic.txt; then
            echo "missing: $line"
            return 1
        fi
    done
    # push 0x1234, the three numbers in parentheses, jmp to 2, jmp back to
    # 1, call, ret, ret, nop
    printf 'push 0x1234\nli 0x11 r2\nlr 0x8(sp) r0\nsr r0 0x0(fp)\njmp 8\njmp -4\ncall 0\nret\nret\nnop\n' > $OUT/generic.expect
    if ! cmp -s $OUT/generic.expect $OUT/generic.dis.s; then
        diff $OUT/generic.expect $OUT/generic.dis.s
        return 1
    fi
}

if describe_generic; then
    echo "passed: asm/generic.s: comments of C and C++, numbers in parentheses, a macro, a weak symbol, sections with flags, .pushsection, .popsection, .balign and local labels"
else
    echo "FAILED: asm/generic.s (see $OUT/generic.txt and $OUT/generic.dis.s)"
    failed=1
fi

# 5. Symbols named like registers

# run NAME OBJECT TITLE: links the object with the start and the output of
# the C suite into NAME.bin and runs it on the emulator; its output must be
# the output of the C file on this computer.
run() {
    if ! $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$1.elf \
            $C/start.o $2 $C/out.o $C/console.o $LIBTCC1 2>> $OUT/$1.log ||
       ! $ELF2FW $OUT/$1.elf $OUT/$1.bin > /dev/null 2>> $OUT/$1.log; then
        cat $OUT/$1.log
        echo "FAILED: $3 (the link)"
        return 1
    fi
    $REFTRACE -q -r -n 50000000 -o $OUT/$1.out $OUT/$1.bin 2>> $OUT/$1.log
    status=$?
    if [ $status -ne 0 ]; then
        cat $OUT/$1.log
        echo "FAILED: $3 (status $status)"
        return 1
    fi
    if ! cmp -s $OUT/regnames.host.out $OUT/$1.out; then
        diff $OUT/regnames.host.out $OUT/$1.out
        echo "FAILED: $3 (the output differs from that of the C file on this computer)"
        return 1
    fi
    echo "passed: $3 prints what regnames.c prints on this computer:"
    cat $OUT/$1.out
}

cc -I$TESTS/c -o $OUT/regnames.host test/asm/regnames.c $TESTS/c/out.c $TESTS/c/host.c &&
    $OUT/regnames.host > $OUT/regnames.host.out || {
    echo "FAILED: regnames.c on this computer"
    failed=1
}

if $LLVM/clang --target=alm -c -o $OUT/regnames.o test/asm/regnames.s 2> $OUT/regnames.log; then
    describe $OUT/regnames.o > $OUT/regnames.txt
    for name in fp sp lr r0; do
        if ! grep -q "^symbol $name value .* NOTYPE GLOBAL DEFAULT .data$" $OUT/regnames.txt ||
           ! grep -q "^relocation .rela.text [0-9a-f]* R_ALM_LO16 $name + 0$" $OUT/regnames.txt ||
           ! grep -q "^relocation .rela.data [0-9a-f]* R_ALM_32 $name + 0$" $OUT/regnames.txt; then
            echo "FAILED: asm/regnames.s (the symbol $name or its relocations; see $OUT/regnames.txt)"
            failed=1
        fi
    done
    run regnames $OUT/regnames.o asm/regnames.s || failed=1
else
    cat $OUT/regnames.log
    echo "FAILED: asm/regnames.s (clang refuses it)"
    failed=1
fi

# Without the quotes, the name is the register, so a label of that name is
# refused, as `asa` refuses it.
printf '"fp":\n    ret\nr0:\n    ret\n' > $OUT/unquoted.s
if $LLVM/clang --target=alm -c -o $OUT/unquoted.o $OUT/unquoted.s 2> $OUT/unquoted.log; then
    echo "FAILED: the label r0 without quotes was taken"
    failed=1
elif grep -q 'unquoted.s:3:1: error: a label with the name of a register is written in quotes' $OUT/unquoted.log &&
     [ $(grep -c error: $OUT/unquoted.log) -eq 1 ]; then
    echo "passed: the label r0 without quotes is refused, and \"fp\" in quotes is taken"
else
    cat $OUT/unquoted.log
    echo "FAILED: the label r0 without quotes (another error)"
    failed=1
fi

# The same for the assembly that clang writes for the C file.
if ! $LLVM/clang --target=alm -S -I$TESTS/c -o $OUT/regnames.clang.s test/asm/regnames.c 2> $OUT/regnames.clang.log; then
    cat $OUT/regnames.clang.log
    echo "FAILED: regnames.c through clang -S (clang -S refuses it)"
    failed=1
elif ! $LLVM/clang --target=alm -c -o $OUT/regnames.clang.o $OUT/regnames.clang.s 2>> $OUT/regnames.clang.log; then
    cat $OUT/regnames.clang.log
    echo "FAILED: the assembly of regnames.c by clang -S (clang -c refuses it)"
    failed=1
else
    run regnames.clang $OUT/regnames.clang.o "regnames.c through clang -S" || failed=1
fi

# 6. The places of instructions

# A `nop` followed by `.balign 16` falls through 12 bytes of padding into
# `hlt`: three `nop` words (0x00000001), not three `hlt` words (0x00000000).
# Data is padded with zeros.
printf '.section .text\n    nop\n    .balign 16\n    hlt\n.section .data\n    .byte 1\n    .balign 4\n    .byte 2\n' > $OUT/padding.s
if $LLVM/clang --target=alm -c -o $OUT/padding.o $OUT/padding.s &&
   $LLVM/llvm-objcopy -O binary -j .text $OUT/padding.o $OUT/padding.text &&
   $LLVM/llvm-objcopy -O binary -j .data $OUT/padding.o $OUT/padding.data; then
    text=$(od -A n -t x4 $OUT/padding.text | xargs)
    data=$(od -A n -t x1 $OUT/padding.data | xargs)
    if [ "$text" = "00000001 00000001 00000001 00000001 00000000" ] &&
       [ "$data" = "01 00 00 00 02" ]; then
        echo "passed: .balign pads the text with nop and the data with zeros"
    else
        echo "FAILED: the padding (text $text, data $data)"
        failed=1
    fi
else
    echo "FAILED: the padding (the assembly)"
    failed=1
fi

# refused NAME WHAT MESSAGE: NAME.s, written before, must not assemble, and
# clang must print one error, MESSAGE.
refused() {
    if $LLVM/clang --target=alm -c -o $OUT/$1.o $OUT/$1.s 2> $OUT/$1.log; then
        echo "FAILED: $2 was assembled"
        failed=1
    elif grep -q "$3" $OUT/$1.log && [ $(grep -c error: $OUT/$1.log) -eq 1 ]; then
        echo "passed: $2 is refused"
    else
        cat $OUT/$1.log
        echo "FAILED: $2 (another error)"
        failed=1
    fi
}

printf '.section .text\n    .byte 0\n    nop\n' > $OUT/misaligned.s
refused misaligned "an instruction at offset 1" \
    "misaligned.s:3:5: error: an instruction must start at a multiple of 4 bytes"

printf '.section .text\nf:\n    jmp _back\n    .space 204800\n_back:\n    ret\n' > $OUT/jmp.s
refused jmp "a jmp 200 KB away in its section" \
    "jmp.s:3:.*: error: the target is too far for the jump"

printf '.section .text\n.global _back\nf:\n    jmp _back\n    .space 204800\n_back:\n    ret\n' > $OUT/global.s
refused global "a jmp 200 KB away to a global label that is not a function" \
    "global.s:4:.*: error: the target is too far for the jump"

printf '.section .text\n.global g\n.type g, @function\nf:\n    jmp g\n    .space 204800\ng:\n    ret\n' > $OUT/tail.s
if $LLVM/clang --target=alm -c -o $OUT/tail.o $OUT/tail.s &&
   $LLVM/llvm-readelf -r $OUT/tail.o | grep -q ' R_ALM_REL16 .* g + 0$'; then
    echo "passed: a jmp 200 KB away to a function is left to a relocation"
else
    echo "FAILED: a jmp 200 KB away to a function (no R_ALM_REL16 against g)"
    failed=1
fi

exit $failed
