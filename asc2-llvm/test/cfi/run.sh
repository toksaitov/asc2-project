#!/bin/sh
#
# run.sh: the proof of the call frame information of the Alm code generator.
#
# Usage: test/cfi/run.sh, in asc2-llvm after `make` and `ninja -C build
# llvm-dwarfdump`
#
# 1. Each file of codegen/cfi/ is a test of `llc`, run as codegen.sh runs
#    the files of codegen/: its `; RUN:` lines, with `%s` the file and `%t`
#    a scratch file, and `FileCheck` comparing the output with its `CHECK`
#    lines. codegen.sh reads only the top folder, so this script names them.
# 2. The programs of the C suite of asc2-tests and the four of this
#    folder, large.c (a frame beyond a 16-bit displacement), alloca.c
#    (`__builtin_alloca` and an aligned local), saved.c (`r4`-`r7` with
#    distinct values in the caller, each clobbered by the callee) and
#    longjmp.c (`__builtin_longjmp` out of a function that saves `r4`-`r7`,
#    two frames below its setjmp, and out of a recursive function into an
#    older activation of it, and an ordinary load of `sp`), are compiled by
#    clang at -O0 and at -O2, each with -g, -funwind-tables and
#    -fasynchronous-unwind-tables, and without them for the comparison of
#    the images. The call frame information goes in `.debug_frame` alone:
#    the object and the linked ELF have that section and no `.eh_frame`, and
#    the relocations of `.debug_frame` in the object are `R_ALM_32` only.
# 3. `llvm-dwarfdump --verify` passes each ELF. Each function of the
#    program's own object has one FDE, whose range is the function's after
#    linking. The functions of the start file, the assembly helpers, the
#    output functions and the runtime library have none; the script lists
#    them once for each program. A global label in a section of functions
#    counts as a function, since the assembly writes its functions so.
# 4. With -g the object and the ELF have `.debug_info` and `.debug_line`.
#    The image that `asc_elf2fw` writes keeps no debug section: it equals
#    the image of the build without the options, byte for byte.
# 5. Each program runs on the emulator, its output equals the expected one
#    (or it returns 0, for those of this folder), and unwind.py checks its
#    call frame information against the trace of the run, at every
#    instruction of every function that has an FDE.
# 6. flags.mir, a frame beyond a 16-bit displacement with the flags live
#    across a store to its far slot, is compiled by llc and linked with its
#    caller flags.c. Its code must hold `push flags`, the program must return
#    0, and unwind.py must check the rows of `main` and `far` with no
#    difference.
# 7. With -g, the frame base of `jump` in longjmp.c, at -O0 and at -O2, is
#    a location list that covers the function but its `jmp` through a
#    register, the jump of the longjmp, where its frame lies below `sp`: a
#    range ends at the address of the jump, and the next, when code
#    follows, begins at the instruction after it.
# 8. unwind.py must fail, on a run that ends as it should, on each fault
#    planted in the call frame information of a program at -O2: in large.c
#    `r4` saved 4 bytes away from its slot, and the first `.cfi_restore r4`
#    left out of an epilogue; in saved.c the rules of `r4` and `r5` swapped,
#    the first `.cfi_offset r4` made `.cfi_undefined r4`, and the first
#    `.cfi_offset lr` and the first `.cfi_restore lr` left out of the leaf
#    function `clobber`; in longjmp.c `.cfi_undefined r4` after the ordinary
#    load of `sp` in `reload`, and the `.cfi_def_cfa` that reaches the CFA
#    from the copy of `fp`, the first `.cfi_undefined lr` and the
#    `.cfi_restore_state` after the jump, each left out of `jump`. The image
#    of each must equal that of the good build, and unwind.py must check
#    rows and print only the whole difference the fault makes. Before them,
#    `unwind.py --self-test` must pass its replay of stores that name `ip`.
#
# The files it makes are in build/test/cfi. It prints a line for each check
# and exits with 1 when one has failed.

LLVM=build/bin
TESTS=test/codegen/cfi
CSUITE=../asc2-tests
C=$CSUITE/build/c
C_TESTS="calls types varargs ops structs fixed llong mem"
OWN="large alloca saved longjmp"
RT=build/lib/clang/23/lib/alm/libclang_rt.builtins.a
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace
UNWIND=test/cfi/unwind.py
OUT=build/test/cfi
# The value of a hexadecimal number as llvm-readelf writes it, for awk, which
# reads only decimal numbers portably.
HEX='
    function hex(text,    i, n) {
        n = 0
        for (i = 1; i <= length(text); i++)
            n = n * 16 + index("0123456789abcdef", substr(text, i, 1)) - 1
        return n
    }
'

cd "$(dirname "$0")/../.." || exit 1

for tool in llc FileCheck not ld.lld clang llvm-dwarfdump llvm-objdump llvm-readelf llvm-nm; do
    if [ ! -x $LLVM/$tool ]; then
        echo "FAILED: $LLVM/$tool is not built; run make first"
        exit 1
    fi
done
if [ ! -f $RT ]; then
    echo "FAILED: $RT is not built; run make first"
    exit 1
fi

for dir in ../asc2-tools/elf2fw ../asc2-tools/reftrace; do
    if ! make -s -C $dir > /dev/null; then
        echo "FAILED: make in $dir"
        exit 1
    fi
done

mkdir -p $OUT
mkdir -p "$PWD/build/tmp" || exit 1
# A signal while mktemp runs is held until the shell has the path to
# remove; mktemp itself ignores it.
TMP=
held=
trap '[ -z "$TMP" ] || rm -rf "$TMP"' EXIT
trap 'held=1' HUP INT TERM
TMP=$(trap '' HUP INT TERM; mktemp -d "$PWD/build/tmp/cfi.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1
export TMP
failed=0
count=0

# 1. The tests of llc

for test in $TESTS/*.ll; do
    name=$(basename $test .ll)
    grep '^; RUN: ' $test | sed -e 's/^; RUN: //' -e "s|%s|$test|g" \
        -e "s|%t|\"\$TMP/$name.tmp\"|g" > $OUT/$name.run
    if [ ! -s $OUT/$name.run ]; then
        echo "FAILED: codegen/cfi/$name.ll has no RUN line"
        failed=1
        continue
    fi
    count=$((count + 1))
    if PATH="$(pwd)/$LLVM:$PATH" sh -e $OUT/$name.run > $OUT/$name.log 2>&1; then
        echo "passed: codegen/cfi/$name.ll"
    else
        cat $OUT/$name.log
        echo "FAILED: codegen/cfi/$name.ll"
        failed=1
    fi
done

# 2. to 5. The programs

if ! make -s -C $CSUITE c-suite > $OUT/c-suite.log 2>&1; then
    cat $OUT/c-suite.log
    echo "FAILED: make c-suite in $CSUITE"
    exit 1
fi

# source_of TEST: the C file of a program
source_of() {
    case " $OWN " in
    *" $1 "*) echo test/cfi/$1.c ;;
    *) echo $CSUITE/c/$1.c ;;
    esac
}

# build TEST LEVEL NAME [OPTION]: compile, link and convert a program
build() {
    objs="$OUT/$3.o"
    if [ -f $C/${1}_asm.o ]; then
        objs="$objs $C/${1}_asm.o"
    fi
    $LLVM/clang --target=alm $2 $4 -ffreestanding -I$CSUITE/c \
            -c $(source_of $1) -o $OUT/$3.o 2> $OUT/$3.cc.log &&
        $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$3.elf \
            $C/start.o $objs $C/out.o $C/console.o $RT 2> $OUT/$3.ld.log &&
        $ELF2FW $OUT/$3.elf $OUT/$3.bin > /dev/null
}

# sections FILE: the names of the sections of an object or an ELF
sections() {
    $LLVM/llvm-readelf -S -W $1 | sed -n 's/^ *\[ *[0-9]*\] \([^ ]*\) .*/\1/p'
}

# frames NAME: check the sections, the relocations and the FDEs of a build
frames() {
    for file in $OUT/$1.o $OUT/$1.elf; do
        if ! sections $file | grep -qx '\.debug_frame'; then
            echo "$file has no .debug_frame"
            return 1
        fi
        if sections $file | grep -q 'eh_frame'; then
            echo "$file has .eh_frame"
            return 1
        fi
    done
    $LLVM/llvm-readelf -r -W $OUT/$1.o | awk '
        /^Relocation section / { inside = ($3 == "'"'"'.rela.debug_frame'"'"'"); next }
        inside && /^[0-9a-f]+ / { n++; if ($3 != "R_ALM_32") bad = bad " " $3 }
        END { if (bad != "" || n == 0) { print "relocations of .debug_frame:" bad " (" n ")"; exit 1 } }
    ' || return 1
    if ! $LLVM/llvm-dwarfdump --verify $OUT/$1.elf > $OUT/$1.verify 2>&1; then
        cat $OUT/$1.verify
        return 1
    fi
    # The functions of the program's own object, then those of the ELF with
    # their ranges, then the FDEs.
    $LLVM/llvm-nm --defined-only $OUT/$1.o | awk '$2 == "T" || $2 == "t" { print $3 }' \
        > $TMP/own
    # A function written in assembly is a global label with no type and no
    # size inside a section that holds functions; a label at the section's
    # end, as `_etext`, is not one.
    $LLVM/llvm-readelf -S -s -W $OUT/$1.elf | awk "$HEX"'
        /^ *\[ *[0-9]+\] [^ ]/ {
            line = $0
            sub(/^ *\[ */, "", line)
            split(line, field, /[] ]+/)
            limit[field[1]] = hex(field[4]) + hex(field[6])
            next
        }
        $4 == "FUNC" { code[$7] = 1; print $8, $2, $3; next }
        $4 == "NOTYPE" && $5 == "GLOBAL" { label[$8] = $7 " " $2 }
        END {
            for (name in label) {
                split(label[name], field, " ")
                if (field[1] in code && hex(field[2]) < limit[field[1]])
                    print name, field[2], 0
            }
        }
    ' | sort > $TMP/functions
    $LLVM/llvm-dwarfdump --debug-frame $OUT/$1.elf |
        sed -n 's/^.* FDE cie=[0-9a-f]* pc=\([0-9a-f]*\)\.\.\.\([0-9a-f]*\)$/\1 \2/p' > $TMP/fdes
    awk -v listed=$TMP/none "$HEX"'
        FILENAME ~ /own$/ { own[$1] = 1; next }
        FILENAME ~ /fdes$/ { low[++fdes] = hex($1); high[fdes] = hex($2); next }
        {
            start = hex($2)
            end = start + ($3 > 0 ? $3 : 1)
            n = 0
            exact = 0
            for (i = 1; i <= fdes; i++) {
                if (low[i] < end && start < high[i]) {
                    n++
                    exact = (low[i] == start && high[i] == end)
                }
            }
            if ($1 in own) {
                if (n != 1 || !exact) {
                    printf "%s has %d FDEs, not one with its range %x...%x\n", $1, n, start, end
                    bad = 1
                }
                found++
            } else if (n != 0) {
                print $1 ", not compiled with the options, has an FDE"
                bad = 1
            } else {
                none = none " " $1
            }
        }
        END {
            if (found == 0) {
                print "no function of the object is in the ELF"
                bad = 1
            }
            print substr(none, 2) > listed
            exit bad
        }
    ' $TMP/own $TMP/fdes $TMP/functions
}

# check TEST LEVEL OPTION TAG: build a program with an option and check it
check() {
    name=$1$2$4
    if ! build $1 $2 $name $3; then
        cat $OUT/$name.cc.log $OUT/$name.ld.log 2> /dev/null
        echo "FAILED: $1 at $2 with $3 (the build)"
        failed=1
        return
    fi
    if ! frames $name > $OUT/$name.frames 2>&1; then
        cat $OUT/$name.frames
        echo "FAILED: $1 at $2 with $3 (the call frame information of the files)"
        failed=1
        return
    fi
    for file in $OUT/$name.o $OUT/$name.elf; do
        for section in .debug_info .debug_line; do
            if [ $3 = -g ] && ! sections $file | grep -qx "\\$section"; then
                echo "FAILED: $1 at $2 with $3 ($file has no $section)"
                failed=1
                return
            fi
        done
    done
    if ! cmp -s $OUT/$1$2.bin $OUT/$name.bin; then
        echo "FAILED: $1 at $2 with $3 (the image differs from the build without it)"
        failed=1
        return
    fi
    { $REFTRACE -n 50000000 -o $OUT/$name.out $OUT/$name.bin 2> $OUT/$name.log
      echo $? > $TMP/status; } | python3 $UNWIND --bin $LLVM $OUT/$name.elf - > $OUT/$name.unwind
    unwound=$?
    status=$(cat $TMP/status)
    case " $OWN " in
    *" $1 "*) expected=0 ;;
    *) expected=$(cmp -s $C/$1.expect $OUT/$name.out && echo 0 || echo output) ;;
    esac
    if [ $status -ne 0 ] || [ $expected != 0 ]; then
        cat $OUT/$name.log
        echo "FAILED: $1 at $2 with $3 on the emulator (status $status, $expected)"
        failed=1
    elif [ $unwound -ne 0 ]; then
        cat $OUT/$name.unwind
        echo "FAILED: $1 at $2 with $3 (unwind.py)"
        failed=1
    else
        echo "passed: $1 at $2 with $3, $(tail -n 1 $OUT/$name.unwind | sed 's/^unwind: [^:]*: //')"
        count=$((count + 1))
    fi
}

for test in $C_TESTS $OWN; do
    for level in -O0 -O2; do
        if ! build $test $level $test$level; then
            cat $OUT/$test$level.cc.log $OUT/$test$level.ld.log 2> /dev/null
            echo "FAILED: $test at $level (the build without the options)"
            failed=1
            continue
        fi
        check $test $level -g -g
        check $test $level -funwind-tables -unwind
        check $test $level -fasynchronous-unwind-tables -async
    done
    echo "no FDE in $test: $(cat $TMP/none)"
done

# 6. A far frame with live flags

flags() {
    name=flags
    if ! $LLVM/llc -mtriple=alm -start-before=prolog-epilog -verify-machineinstrs \
            -filetype=obj test/cfi/flags.mir -o $OUT/$name-far.o 2> $OUT/$name.cc.log ||
       ! $LLVM/clang --target=alm -O2 -g -ffreestanding -I$CSUITE/c \
            -c test/cfi/flags.c -o $OUT/$name.o 2>> $OUT/$name.cc.log ||
       ! $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$name.elf $C/start.o \
            $OUT/$name.o $OUT/$name-far.o $C/out.o $C/console.o $RT 2> $OUT/$name.ld.log ||
       ! $ELF2FW $OUT/$name.elf $OUT/$name.bin > /dev/null; then
        cat $OUT/$name.cc.log $OUT/$name.ld.log 2> /dev/null
        echo "FAILED: flags (the build)"
        failed=1
        return
    fi
    if ! $LLVM/llvm-objdump -d $OUT/$name-far.o | grep -q 'push[[:space:]]*flags'; then
        echo "FAILED: flags (no push flags in far)"
        failed=1
        return
    fi
    { $REFTRACE -n 50000000 -o $OUT/$name.out $OUT/$name.bin 2> $OUT/$name.log
      echo $? > $TMP/status; } | python3 $UNWIND --bin $LLVM $OUT/$name.elf - > $OUT/$name.unwind
    unwound=$?
    status=$(cat $TMP/status)
    if [ $status -ne 0 ]; then
        cat $OUT/$name.log
        echo "FAILED: flags on the emulator (status $status)"
        failed=1
    elif [ $unwound -ne 0 ]; then
        cat $OUT/$name.unwind
        echo "FAILED: flags (unwind.py)"
        failed=1
    elif ! tail -n 1 $OUT/$name.unwind | grep -q ' in 2 functions, '; then
        tail -n 1 $OUT/$name.unwind
        echo "FAILED: flags (unwind.py must check two functions, main and far)"
        failed=1
    else
        echo "passed: flags, $(tail -n 1 $OUT/$name.unwind | sed 's/^unwind: [^:]*: //')"
        count=$((count + 1))
    fi
}

flags

# 7. The frame base at the jump of a longjmp

# framebase NAME: check that the ranges of the frame base of `jump` in a
# build with -g leave out the jump through a register and nothing else
framebase() {
    $LLVM/llvm-objdump -d --no-show-raw-insn $OUT/$1.elf | awk '
        /^[0-9a-f]+ <jump>:$/ { inside = 1; next }
        inside && NF == 0 { exit }
        inside { sub(/:$/, "", $1); print $1, $2, $3 }
    ' > $TMP/code
    $LLVM/llvm-dwarfdump --debug-info --name=jump $OUT/$1.elf > $OUT/$1.base
    awk "$HEX"'
        function range(from, to) { return sprintf("[0x%x, 0x%x)", from, to) }
        FILENAME ~ /code$/ {
            address[++n] = hex($1)
            if ($2 == "jmp" && $3 ~ /^r[0-7]$/) {
                jumps++
                jump = n
            }
            next
        }
        /DW_AT_low_pc/ { sub(/^.*\(0x/, ""); sub(/\).*$/, ""); low = hex($0); next }
        /DW_AT_high_pc/ { sub(/^.*\(0x/, ""); sub(/\).*$/, ""); high = hex($0); next }
        match($0, /\[0x[0-9a-f]+, 0x[0-9a-f]+\)/) {
            split(substr($0, RSTART + 3, RLENGTH - 4), field, /, 0x/)
            found = found " " range(hex(field[1]), hex(field[2]))
        }
        END {
            if (jumps != 1) {
                printf "jump has %d jumps through a register, not one\n", jumps
                exit 1
            }
            at = address[jump]
            after = jump < n ? address[jump + 1] : high
            if (low < at)
                expected = expected " " range(low, at)
            if (after < high)
                expected = expected " " range(after, high)
            if (found != expected) {
                printf "the frame base of jump has the ranges%s, not%s, around its jmp at 0x%x\n", \
                    found == "" ? " none" : found, expected, at
                exit 1
            }
            printf "its jmp at 0x%x left out:%s\n", at, found
        }
    ' $TMP/code $OUT/$1.base
}

for level in -O0 -O2; do
    name=longjmp$level-g
    if framebase $name > $OUT/$name.ranges 2>&1; then
        echo "passed: the frame base of jump in longjmp at $level with -g, $(cat $OUT/$name.ranges)"
        count=$((count + 1))
    else
        cat $OUT/$name.ranges
        echo "FAILED: the frame base of jump in longjmp at $level with -g"
        failed=1
    fi
done

# 8. The planted faults

# The replay of stores that name `ip`, which no program here makes: a store
# from the boot ROM cannot reach RAM, and one to the ROM faults.
if python3 $UNWIND --self-test > $OUT/self-test.log; then
    echo "passed: unwind.py --self-test, $(tail -n 1 $OUT/self-test.log | sed 's/^unwind: self-test: //')"
    count=$((count + 1))
else
    cat $OUT/self-test.log
    echo "FAILED: unwind.py --self-test"
    failed=1
fi

# first FROM TO FILE: FILE with its first line equal to FROM replaced by TO,
# in which awk makes each `\n` a new line, or left out when TO is empty
first() {
    awk -v from="$1" -v to="$2" '
        !done && $0 == from { done = 1; if (to != "") print to; next }
        { print }
    ' "$3"
}

# plant TEST NAME WHAT DIFFERENCE FROM TO [FROM TO ...]: build a program of
# this folder at -O2 with -g with the CFI directives its assembly has after
# each first line FROM is replaced by its TO, then require that its image
# equals that of the good build, that it still runs to its end, that
# unwind.py checks rows and fails, and that every difference it prints is
# the whole of DIFFERENCE, an extended regular expression
plant() {
    test=$1
    name=$1-$2
    what=$3
    difference=$4
    shift 4
    if ! $LLVM/clang --target=alm -O2 -g -ffreestanding -I$CSUITE/c -S test/cfi/$test.c \
            -o $OUT/$name.s 2> $OUT/$name.cc.log; then
        cat $OUT/$name.cc.log
        echo "FAILED: $test with $what (the assembly)"
        failed=1
        return
    fi
    cp $OUT/$name.s $OUT/$name.bad.s
    while [ $# -ge 2 ]; do
        first "$1" "$2" $OUT/$name.bad.s > $OUT/$name.next.s
        if cmp -s $OUT/$name.bad.s $OUT/$name.next.s; then
            echo "FAILED: $test at -O2 with -g has no line '$1' to plant $what in"
            failed=1
            return
        fi
        mv $OUT/$name.next.s $OUT/$name.bad.s
        shift 2
    done
    if ! $LLVM/clang --target=alm -c $OUT/$name.bad.s -o $OUT/$name.o 2> $OUT/$name.cc.log ||
       ! $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$name.elf \
            $C/start.o $OUT/$name.o $C/out.o $C/console.o $RT 2> $OUT/$name.ld.log ||
       ! $ELF2FW $OUT/$name.elf $OUT/$name.bin > /dev/null; then
        cat $OUT/$name.cc.log $OUT/$name.ld.log 2> /dev/null
        echo "FAILED: $test with $what (the build)"
        failed=1
        return
    fi
    # A fault in the directives alone leaves the program as it was.
    if ! cmp -s $OUT/$test-O2-g.bin $OUT/$name.bin; then
        echo "FAILED: $test with $what (the image differs from that of the good -O2 -g build)"
        failed=1
        return
    fi
    { $REFTRACE -n 50000000 -o $OUT/$name.out $OUT/$name.bin 2> $OUT/$name.log
      echo $? > $TMP/status; } | python3 $UNWIND --bin $LLVM $OUT/$name.elf - > $OUT/$name.unwind
    unwound=$?
    status=$(cat $TMP/status)
    rows=$(tail -n 1 $OUT/$name.unwind | sed -n 's/^unwind: [^:]*: \([0-9]*\) rows .*/\1/p')
    if [ $status -ne 0 ]; then
        cat $OUT/$name.log
        echo "FAILED: $test with $what on the emulator (status $status)"
        failed=1
    elif [ $unwound -ne 1 ] || [ -z "$rows" ] || [ "$rows" -eq 0 ]; then
        cat $OUT/$name.unwind
        echo "FAILED: unwind.py checks no row or finds no difference in $test with $what"
        failed=1
    elif ! grep -Eq "^unwind: $difference\$" $OUT/$name.unwind ||
         sed '$d' $OUT/$name.unwind | grep -Evq "^unwind: $difference\$"; then
        cat $OUT/$name.unwind
        echo "FAILED: unwind.py finds other differences in $test with $what than '$difference'"
        failed=1
    else
        echo "passed: unwind.py fails on $test with $what, $(tail -n 1 $OUT/$name.unwind | sed 's/^unwind: [^:]*: //')"
        count=$((count + 1))
    fi
}

# r4 saved 4 bytes away from its slot, with the frame chain intact: the
# replay reads the slot of r5, whose value differs.
plant large offset 'r4 at CFA-16' \
    'fill\+0x[0-9a-f]+ \(order [0-9]+\): r4 is 0x[0-9a-f]+, 0x[0-9a-f]+ at the entry' \
    '	.cfi_offset r4, -12' '	.cfi_offset r4, -16'
# The first `.cfi_restore r4`, in the epilogue of fill, left out: the rule
# keeps r4 in its slot after `mov fp sp` has released it. The slot still
# holds the value, so only the check of sp sees the fault.
plant large restore 'no .cfi_restore r4 in the epilogue' \
    'fill\+0x[0-9a-f]+ \(order [0-9]+\): the slot of r4 at 0x[0-9a-f]+ is below sp 0x[0-9a-f]+' \
    '	.cfi_restore r4' ''
# The rules of r4 and r5 in clobber swapped. Were the two equal on entry, as
# the zeros of the start file, each slot would give the right value.
plant saved swap 'the rules of r4 and r5 swapped' \
    'clobber\+0x[0-9a-f]+ \(order [0-9]+\): r4 is 0x5555, 0x4444 at the entry; r5 is 0x4444, 0x5555 at the entry' \
    '	.cfi_offset r4, -12' '	.cfi_offset r4, -16' \
    '	.cfi_offset r5, -16' '	.cfi_offset r5, -12'
# The rule of r4 in clobber made undefined, as the longjmp makes it once it
# has loaded sp: in an ordinary body a debugger would lose the caller's r4.
plant saved undefined 'an undefined rule of r4 in the body' \
    'clobber\+0x[0-9a-f]+ \(order [0-9]+\): r4 is undefined outside the jump of a longjmp' \
    '	.cfi_offset r4, -12' '	.cfi_undefined r4'
# An undefined rule of r4 after the load of sp in reload, which puts sp at
# its entry CFA: only the jump of a longjmp follows such a load with one.
plant longjmp reload 'an undefined rule of r4 after an ordinary load of sp' \
    'reload\+0x[0-9a-f]+ \(order [0-9]+\): r4 is undefined outside the jump of a longjmp' \
    '	lr	-4(sp) sp' '	lr	-4(sp) sp\n	.cfi_undefined r4'
# The first `.cfi_offset lr`, in the prologue of clobber, left out. clobber
# calls nothing, so lr keeps the return address and the rule `same` gives
# the right value: only the check of the rule after `push lr` sees it.
plant saved push 'no .cfi_offset lr in the prologue' \
    'clobber\+0x[0-9a-f]+ \(order [0-9]+\): the rule of lr after push lr is same, \[CFA-4\] expected' \
    '	.cfi_offset lr, -4' ''
# The first `.cfi_restore lr`, in the epilogue of clobber, left out: the
# rule keeps lr in the slot that `pop lr` has released.
plant saved pop 'no .cfi_restore lr in the epilogue' \
    'clobber\+0x[0-9a-f]+ \(order [0-9]+\): the slot of lr at 0x[0-9a-f]+ is below sp 0x[0-9a-f]+; the rule of lr after pop lr is \[CFA-4\], same expected' \
    '	.cfi_restore lr' ''
# The rule of the CFA through the copy of fp left out of the longjmp: from
# its load of fp, fp+8 is the CFA of the frame it jumps to, and the slots
# of lr and fp there hold the values of that frame.
plant longjmp cfa 'no .cfi_def_cfa r2, 8 in the longjmp' \
    'jump\+0x[0-9a-f]+ \(order [0-9]+\): the CFA is 0x[0-9a-f]+, 0x[0-9a-f]+ at the entry(; the return address is 0x[0-9a-f]+, 0x[0-9a-f]+ at the entry; fp is 0x[0-9a-f]+, 0x[0-9a-f]+ at the entry)?' \
    '	.cfi_def_cfa r2, 8' ''
# The first `.cfi_undefined lr` left out: once the longjmp has loaded sp,
# the rule keeps lr in a slot below it.
plant longjmp undefined 'no .cfi_undefined lr in the longjmp' \
    'jump\+0x[0-9a-f]+ \(order [0-9]+\): the slot of lr at 0x[0-9a-f]+ is below sp 0x[0-9a-f]+' \
    '	.cfi_undefined lr' ''
# The `.cfi_restore_state` after the jump left out: the return of jump,
# which follows it, keeps the rules of the longjmp, reaches the CFA from
# r2, which it never set, and gives lr, fp and the saved registers no value
# at rows that are not the jump.
plant longjmp state 'no .cfi_restore_state after the longjmp' \
    'jump\+0x[0-9a-f]+ \(order [0-9]+\): (the CFA is 0x[0-9a-f]+, 0x[0-9a-f]+ at the entry|lr is undefined outside the jump of a longjmp)(; (lr|r4|r5|r6|r7|fp) is undefined outside the jump of a longjmp)*' \
    '	.cfi_restore_state' ''

if [ $failed -eq 0 ]; then
    echo "cfi: $count checks passed, the planted faults included"
fi
exit $failed
