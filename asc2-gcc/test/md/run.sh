#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# Checks each pattern of the machine description on the emulator. f.c has
# one small function for each pattern; main.c calls them as cases.h says
# and compares their values with those that the same calls give on the
# host, which expect.c prints. The test runs at -O0 and at -O2, finds the
# instruction each pattern should give in the assembly of f.c, and the
# pattern itself in the final RTL where two patterns give the same
# instruction, and makes sure that a run with one planted wrong value
# fails at that value.
#
#     sh test/md/run.sh
#
# The script needs `make` in this directory, `make` in `../asc2-llvm`, and
# `make` in `../asc2-assembler` and `../asc2-tools`. A helper that GCC
# calls, such as __divsi3, comes from Clang's runtime in `../asc2-llvm`.

cd "$(dirname "$0")/../.." || exit 1

GCC=build/install/bin/alm-elf-gcc
LLVM=../asc2-llvm
RT=$LLVM/build/lib/clang/23/lib/alm/libclang_rt.builtins.a
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace
SRC=test/md

# The number of the check that the planted run spoils: the first of
# jump_table's
PLANT=160

fail()
{
    echo "FAILED: md ($1)"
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
TMP=$(trap '' HUP INT TERM; mktemp -d "$(pwd)/build/tmp/md.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1

# body O FUNCTION: the lines of FUNCTION in the assembly at -O
body()
{
    awk -v f="$2:" '
        $1 == f { on = 1; next }
        on && /^[A-Za-z_][A-Za-z0-9_]*:/ { exit }
        on { print }
    ' $TMP/f$1.s
}

# has O FUNCTION PATTERN: the body of FUNCTION in the assembly at -O has an
# instruction that matches the extended regular expression PATTERN
has()
{
    body $1 $2 | grep -Eq "^[[:space:]]+($3)([[:space:]]|\$)" ||
        fail "-O$1 $2 has no $3"
}

# rtl O FUNCTION: the final RTL of FUNCTION at -O
rtl()
{
    awk -v f="$2" '/^;; Function / { on = ($3 == f) } on' $TMP/f$1.rtl
}

# insns O FUNCTION: a line for each insn of FUNCTION in the final RTL at
# -O: the name of its pattern, and "clobber" when it clobbers the flags
insns()
{
    rtl $1 $2 | awk '
        /^\((insn|jump_insn|call_insn|note|code_label|barrier) / {
            if (name != "")
                print name, clobber
            name = ""
            clobber = ""
        }
        /clobber \(reg:CC 12 flags\)/ { clobber = "clobber" }
        match($0, /\{[^}]*\}$/) { name = substr($0, RSTART + 1, RLENGTH - 2) }
        END { if (name != "") print name, clobber }
    '
}

# pattern O FUNCTION NAME: FUNCTION at -O has an insn of the pattern NAME
pattern()
{
    insns $1 $2 | grep -q "^$3 " || fail "-O$1 $2 has no insn $3"
}

# The expected values, from the host
cc -std=gnu11 -O1 -o $TMP/expect $SRC/expect.c $SRC/f.c || fail expect.c
$TMP/expect > $TMP/expect.h || fail expect

$ASA -c ../asc2-tests/c/start.s $TMP/start.o > /dev/null || fail start.s

# link O PLANT: compiles at -O, links with main.c and runs the image; the
# status is that of the run
link()
{
    $GCC -O$1 -DPLANT=$2 -I$TMP -c -o $TMP/main$1.o $SRC/main.c ||
        fail "-O$1 main.c"
    $LLVM/build/bin/ld.lld -T $LLVM/test/link/firmware.ld -o $TMP/md$1.elf \
        $TMP/start.o $TMP/main$1.o $TMP/f$1.o $RT || fail "-O$1 link"
    $ELF2FW $TMP/md$1.elf $TMP/md$1.bin > /dev/null || fail "-O$1 elf2fw"
    $REFTRACE -q -r -n 50000000 $TMP/md$1.bin > $TMP/md$1.log 2>&1
}

for o in 0 2; do
    $GCC -O$o -S -fdump-rtl-final=$TMP/f$o.rtl -o $TMP/f$o.s $SRC/f.c ||
        fail "-O$o f.c"
    $GCC -O$o -c -o $TMP/f$o.o $TMP/f$o.s || fail "-O$o f.s"
    link $o 0 || fail "-O$o run: $(tail -n 3 $TMP/md$o.log)"
    # The planted run stops at its check, with the status of a failed
    # check, 1, and the number of the check in r0
    link $o $PLANT
    status=$?
    test $status -eq 1 || fail "-O$o planted run ended with status $status"
    grep -q "failure code $PLANT (0x[0-9a-f]*) in r0" $TMP/md$o.log ||
        fail "-O$o planted run: $(tail -n 1 $TMP/md$o.log)"

    has $o c_small 'li'
    has $o c_big 'li'
    has $o ld_32 'lr'
    has $o st_8 'srb'
    has $o st_16 'srh'
    has $o st_32 'sr'
    has $o ext_s8 'sar 24'
    has $o ext_u8 'and 0xff'
    has $o ext_s16 'sar 16'
    has $o ext_u16 'shr 16'
    has $o add 'add'
    has $o add_imm 'add 1000'
    has $o sub 'sub'
    has $o neg 'not'
    has $o mul 'mul'
    has $o mul_imm 'mul 100'
    has $o sdiv 'call __divsi3'
    has $o udiv 'call __udivsi3'
    has $o smod 'call __modsi3'
    has $o add64 'adc'
    has $o sub64 'sbb'
    has $o neg64 'sbb'
    has $o sum3_64 'adc'
    has $o and 'and'
    has $o and_imm 'and 4080'
    has $o or 'or'
    has $o xor 'xor'
    has $o not 'not'
    has $o shl 'shl r[0-7]'
    has $o sar 'sar r[0-7]'
    has $o shr 'shr r[0-7]'
    has $o shl_imm 'shl 7'
    has $o sar_imm 'sar 9'
    has $o shr_imm 'shr 31'
    has $o popcnt 'popcnt'
    for f in br_eq br_ne br_lt br_le br_gt br_ge br_b br_be br_a br_ae; do
        has $o $f 'cmp'
    done
    has $o br_eq 'je|jne'
    has $o br_ne 'je|jne'
    has $o br_lt 'jl|jge|jg|jle'
    has $o br_le 'jl|jge|jg|jle'
    has $o br_gt 'jl|jge|jg|jle'
    has $o br_ge 'jl|jge|jg|jle'
    has $o br_b 'jb|jae|ja|jbe'
    has $o br_be 'jb|jae|ja|jbe'
    has $o br_a 'jb|jae|ja|jbe'
    has $o br_ae 'jb|jae|ja|jbe'
    has $o br_imm 'cmp -300'
    has $o set_eq 'sete'
    has $o set_ne 'setne'
    has $o set_lt 'setl|setg'
    has $o set_le 'setle|setge'
    has $o set_gt 'setg|setl'
    has $o set_ge 'setge|setle'
    has $o set_b 'setb|seta'
    has $o set_be 'setbe|setae'
    has $o set_a 'seta|setb'
    has $o set_ae 'setae|setbe'
    has $o indirect_jump 'jmp r[0-7]'
    has $o direct_call 'call id'
    has $o indirect_call 'call r[0-7]'

    # The carry of add and the borrow of sub are told apart in RTL
    rtl $o add64 | grep -q UNSPEC_CARRY || fail "-O$o add64 has no carry"
    rtl $o sub64 | grep -q UNSPEC_BORROW || fail "-O$o sub64 has no borrow"
    rtl $o sub64 | grep -q UNSPEC_CARRY && fail "-O$o sub64 has a carry"

    # Each compare of the tests of the flags is the insn right before its
    # jump or set, and the arithmetic of cmp_clobber clobbers the flags
    for f in cmp_clobber cmp_spill; do
        insns $o $f > $TMP/$f$o.insns
        grep -q '^\*cmpsi ' $TMP/$f$o.insns || fail "-O$o $f has no compare"
        awk '
            after && !/^\*(branch|setcc) / { bad = 1 }
            { after = /^\*cmpsi / }
            END { exit bad || after }
        ' $TMP/$f$o.insns || fail "-O$o $f has a compare apart from its use"
    done
    for p in addsi3 xorsi3 '\*ashlsi3'; do
        grep -q "^$p " $TMP/cmp_clobber$o.insns ||
            fail "-O$o cmp_clobber has no $p"
        grep "^$p " $TMP/cmp_clobber$o.insns | grep -vq ' clobber$' &&
            fail "-O$o $p of cmp_clobber clobbers no flags"
    done

    # A branch beyond 128 KB jumps through lr; at -O0 one is unconditional
    body $o far_loop > $TMP/far$o.s
    grep -Eq '^[[:space:]]+j[a-z]+ \.Lfar[0-9]+$' $TMP/far$o.s ||
        fail "-O$o far_loop has no long conditional jump"
    long=$(grep -c '^[[:space:]]*jmp lr$' $TMP/far$o.s)
    over=$(grep -Ec '^[[:space:]]+j[a-z]+ \.Lfar[0-9]+$' $TMP/far$o.s)
    if [ $o = 0 ]; then
        test $long -gt $over || fail "-O0 far_loop has no long jmp"
    fi
done

# A load and its extension are one instruction once combine has run: the
# extending load, and not the plain load of movqi or movhi, which gives
# the same lrbu or lrhu
pattern 2 ld_s8 '\*extendqisi2_load'
pattern 2 ld_u8 '\*zero_extendqisi2_load'
pattern 2 ld_s16 '\*extendhisi2_load'
pattern 2 ld_u16 '\*zero_extendhisi2_load'
has 2 ld_s8 'lrb'
has 2 ld_u8 'lrbu'
has 2 ld_s16 'lrh'
has 2 ld_u16 'lrhu'

# The operands of the compare of cmp_spill come from the frame: values
# spilled below fp, and the compare right after a load of one back
has 2 cmp_spill 'sr r[0-7] -[0-9]+\(fp\)'
body 2 cmp_spill | awk '
    $1 == "cmp" { found = 1; ok = prev ~ /^lr -[0-9]+\(fp\)$/ }
    $1 !~ /^[.#]/ { prev = $1 " " $2 }
    END { exit !(found && ok) }
' || fail "-O2 cmp_spill compares no value loaded back from the frame"

# GCC lowers a switch to a jump table only when optimizing; at -O0 it
# compares case by case, on every target
has 2 jump_table 'jmp r[0-7]'
has 2 jump_table '\.long'

# li takes any 32-bit value, and the assembler makes it li and lih
for f in c_big c_high; do
    $LLVM/build/bin/llvm-objdump -d --disassemble-symbols=$f $TMP/f2.o |
        grep -q 'lih' || fail "$f has no lih"
done

echo "passed: md"
