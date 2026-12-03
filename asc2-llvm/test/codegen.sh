#!/bin/sh
#
# codegen.sh: the proof of the instruction selection of the Alm code
# generator.
#
# Usage: test/codegen.sh, in asc2-llvm after `make`
#
# 1. Each file of codegen/ is a test of `llc` as LLVM writes them: its
#    `; RUN:` lines are run, with `%s` the file, `%t` a scratch file, quoted,
#    in a directory of build/tmp that the script removes when it exits, and
#    the programs of build/bin first in PATH; a line that fails stops the
#    test. `FileCheck` compares the output of `llc` with the `CHECK` lines of
#    the file. A file holds one group of what the selector does: arithmetic,
#    comparisons, memory, calls and so on. A test of a function that calls
#    another, takes the address of a local or has `...` stops after
#    instruction selection (`-stop-after=finalize-isel`) and checks the
#    machine instructions there; the others check the assembly.
# 2. codegen/run/run.ll runs on the emulator, compiled at -O0 and at -O2:
#    `llc` writes its assembly, `asa` assembles it, `ld.lld` links it with
#    the harness codegen/run/harness.s, and the emulator runs it. `run`
#    checks each result against the value the host computed. `asa` takes
#    the instructions, the labels and `.long`; the other directives are
#    left out or written as `asa` writes them, and the local labels of LLVM,
#    `.LBB0_1`, become `_LBB0_1`, since a name that begins with a dot is a
#    directive for `asa`.
# 3. The C suite of asc2-tests, compiled by clang at -O0 and at -O2: `make
#    c-suite` there builds the start code, the output functions and the
#    expected output of each test; each test is compiled by `clang -c`,
#    linked by `ld.lld` with those and the runtime library of `make`, and
#    run on the emulator, and its output must equal the expected one. clang
#    defines `__asc2__`, so each test takes the path it takes with TinyCC.
#    Each test runs a second time with `-mlong-calls`: each call loads the
#    address with `li` and `lih` and calls through a register.
# 4. test/array.c, the builtins of the dot-product unit, and test/sjlj.c,
#    `__builtin_setjmp` and `__builtin_longjmp`, each compiled by clang at
#    -O0 and at -O2, linked as the C suite is and run on the emulator. Each
#    prints a line for each check that fails and returns its number.
#
# The files it makes are in build/test/codegen. It prints a line for each
# check and exits with 1 when one has failed.

LLVM=build/bin
TESTS=test/codegen
CSUITE=../asc2-tests
C=$CSUITE/build/c
C_TESTS="calls types varargs ops structs fixed llong mem"
RT=build/lib/clang/23/lib/alm/libclang_rt.builtins.a
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace
OUT=build/test/codegen

cd "$(dirname "$0")/.." || exit 1

for tool in llc FileCheck not ld.lld clang; do
    if [ ! -x $LLVM/$tool ]; then
        echo "FAILED: $LLVM/$tool is not built; run make first"
        exit 1
    fi
done
if [ ! -f $RT ]; then
    echo "FAILED: $RT is not built; run make first"
    exit 1
fi

for dir in ../asc2-assembler ../asc2-tools/elf2fw ../asc2-tools/reftrace; do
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
TMP=$(trap '' HUP INT TERM; mktemp -d "$PWD/build/tmp/codegen.XXXXXX") || exit 1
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
        echo "FAILED: codegen/$name.ll has no RUN line"
        failed=1
        continue
    fi
    count=$((count + 1))
    if PATH="$(pwd)/$LLVM:$PATH" sh -e $OUT/$name.run > $OUT/$name.log 2>&1; then
        echo "passed: codegen/$name.ll"
    else
        cat $OUT/$name.log
        echo "FAILED: codegen/$name.ll"
        failed=1
    fi
done

# 2. On the emulator

# The assembly of llc as asa takes it.
to_asa() {
    awk '
        { sub(/[ \t]*#.*$/, "") }
        /^[ \t]*$/ { next }
        { gsub(/\.L/, "_L") }
        /^[ \t]*\.globl[ \t]/ { print ".global " $2; next }
        /^[ \t]*\.text[ \t]*$/ { print ".section .text"; next }
        /^[ \t]*\.(data|bss)[ \t]*$/ { print ".section .data"; next }
        /^[ \t]*\.section[ \t]+\.(data|bss|rodata)/ { print ".section .data"; next }
        /^[ \t]*\.p2align[ \t]/ { print "    .align " 2 ^ $2; next }
        /^[ \t]*\.zero[ \t]/ { for (i = 0; i < $2; i++) print "    .byte 0"; next }
        /^[ \t]*\.(long|short|byte)[ \t]/ { print; next }
        /^[ \t]*[.A-Za-z_][A-Za-z0-9_.$]*:/ { print; next }
        /^[ \t]*\./ { next }
        { print }
    ' "$1" > "$2"
}

# run LEVEL: compile run.ll at the level, link it with the harness and run
run() {
    level=$1
    name=run$level
    if ! $LLVM/llc -mtriple=alm -verify-machineinstrs $level $TESTS/run/run.ll \
            -o $OUT/$name.s 2> $OUT/$name.llc.log ||
       ! to_asa $OUT/$name.s $OUT/$name.asa.s ||
       ! $ASA -c $OUT/$name.asa.s $OUT/$name.o 2> $OUT/$name.asa.log ||
       ! $ASA -c $TESTS/run/harness.s $OUT/harness.o ||
       ! $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$name.elf $OUT/harness.o $OUT/$name.o ||
       ! $ELF2FW $OUT/$name.elf $OUT/$name.bin; then
        cat $OUT/$name.llc.log $OUT/$name.asa.log 2> /dev/null
        echo "FAILED: codegen/run/run.ll at $level (the build)"
        failed=1
        return
    fi
    $REFTRACE -r -n 1000000 $OUT/$name.bin > $OUT/$name.log 2>&1
    status=$?
    if [ $status -eq 0 ]; then
        echo "passed: codegen/run/run.ll at $level on the emulator, $(grep -c '^; [0-9]*:' $TESTS/run/run.ll) checks"
    else
        cat $OUT/$name.log
        echo "FAILED: codegen/run/run.ll at $level on the emulator (status $status; r0 is the number of the check)"
        failed=1
    fi
}

run -O0
run -O2

# 3. The C suite

if ! make -s -C $CSUITE c-suite > $OUT/c-suite.log 2>&1; then
    cat $OUT/c-suite.log
    echo "FAILED: make c-suite in $CSUITE"
    exit 1
fi

passed=0
for config in -O0 -O2 -O0,long-calls -O2,long-calls; do
    level=${config%%,*}
    features=
    with=
    if [ $config != $level ]; then
        features=-mlong-calls
        with=" with long calls"
    fi
    for test in $C_TESTS; do
        name=$test$level${features:+-long}
        objs="$OUT/$name.o"
        if [ -f $C/${test}_asm.o ]; then
            objs="$objs $C/${test}_asm.o"
        fi
        if ! $LLVM/clang --target=alm $level $features -ffreestanding -I$CSUITE/c \
                -c $CSUITE/c/$test.c -o $OUT/$name.o 2> $OUT/$name.cc.log ||
           ! $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$name.elf \
                $C/start.o $objs $C/out.o $C/console.o $RT \
                2> $OUT/$name.ld.log ||
           ! $ELF2FW $OUT/$name.elf $OUT/$name.bin > /dev/null; then
            cat $OUT/$name.cc.log $OUT/$name.ld.log 2> /dev/null
            echo "FAILED: c/$test at $level$with (the build)"
            failed=1
            continue
        fi
        $REFTRACE -q -r -n 50000000 -o $OUT/$name.out $OUT/$name.bin 2> $OUT/$name.log
        status=$?
        if [ $status -ne 0 ]; then
            cat $OUT/$name.log
            echo "FAILED: c/$test at $level$with on the emulator (status $status)"
            failed=1
        elif ! cmp -s $C/$test.expect $OUT/$name.out; then
            echo "FAILED: c/$test at $level$with (the output differs; compare $C/$test.expect and $OUT/$name.out)"
            failed=1
        else
            echo "passed: c/$test, compiled by clang at $level$with"
            passed=$((passed + 1))
        fi
    done
done
echo "c-suite with clang: $passed passed"

# 4. The builtins of the dot-product unit, and setjmp and longjmp

for program in array sjlj; do
    for level in -O0 -O2; do
        name=$program$level
        if ! $LLVM/clang --target=alm $level -ffreestanding -I$CSUITE/c \
                -c test/$program.c -o $OUT/$name.o 2> $OUT/$name.cc.log ||
           ! $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$name.elf \
                $C/start.o $OUT/$name.o $C/out.o $C/console.o $RT \
                2> $OUT/$name.ld.log ||
           ! $ELF2FW $OUT/$name.elf $OUT/$name.bin > /dev/null; then
            cat $OUT/$name.cc.log $OUT/$name.ld.log 2> /dev/null
            echo "FAILED: $program at $level (the build)"
            failed=1
            continue
        fi
        $REFTRACE -q -r -n 50000000 -o $OUT/$name.out $OUT/$name.bin 2> $OUT/$name.log
        status=$?
        last=$(tail -n 1 $OUT/$name.out)
        case $status,$last in
        "0,passed: $program ("*)
            echo "$last, compiled by clang at $level"
            ;;
        *)
            cat $OUT/$name.out $OUT/$name.log
            echo "FAILED: $program at $level on the emulator (status $status)"
            failed=1
            ;;
        esac
    done
done

if [ $failed -eq 0 ]; then
    echo "codegen: $count files, 2 runs, $passed C tests, the builtins and setjmp passed"
fi
exit $failed
