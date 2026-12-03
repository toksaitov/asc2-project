#!/bin/sh
#
# frames.sh: the proof of the stack frames, the registers and the branches of
# the Alm code generator.
#
# Usage: test/frames.sh, in asc2-llvm after `make`
#
# 1. Each file of codegen/frames/ that has `# RUN:` lines is a test of `llc`
#    as LLVM writes them: each line is run, with `%s` the file and the
#    programs of build/bin first in PATH, and `FileCheck` compares the
#    output with the `CHECK` lines of the file. The files are MIR, the form
#    of a function after instruction selection, so the tests need no
#    selector of their own.
# 2. Three of them are run on the emulator: `llc` writes their assembly, the
#    assembler `asa` assembles it, `ld.lld` links it with a harness written
#    for `asa` (`frames-run.s`, `relax-run.s`), and the harness calls each
#    function as a C caller does and checks its result and the registers it
#    keeps. `asa` takes the instructions and the labels of the assembly; the
#    directives that it does not take are left out, the local labels are
#    renamed, and `.zero N` becomes N/4 words of zero. Each program is also
#    linked from the object files that `llc -filetype=obj` writes, run, and
#    its image must equal the one from `asa`, byte for byte.
#
# 3. `live40.c` is compiled by clang at -O0 and at -O2 and run on the
#    emulator from `live40-run.s`: 40 values live at once in a frame of
#    64 KB. Its assembly goes through `asa` as above, and the object file of
#    `clang -c` must give the same image.
#    `digits.c` at -O2 must give IR with no vectors, which Alm does not have,
#    and clang -c must compile it. `align8.c` at -O2 runs from `align8-run.s`
#    with its local of 8-byte alignment 4 bytes past a multiple of 8 and at
#    one, and `vla8.c` from `vla8-run.s` the same with an array of variable
#    length beside the local.
#
# The files it makes are in build/test/frames. It prints a line for each
# check and exits with 1 when one has failed.

LLVM=build/bin
FRAMES=test/codegen/frames
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace
OUT=build/test/frames

cd "$(dirname "$0")/.." || exit 1

if [ ! -x $LLVM/llc ]; then
    echo "FAILED: $LLVM/llc is not built; run make first"
    exit 1
fi

for dir in ../asc2-assembler ../asc2-tools/elf2fw ../asc2-tools/reftrace; do
    if ! make -s -C $dir > /dev/null; then
        echo "FAILED: make in $dir"
        exit 1
    fi
done

mkdir -p $OUT
failed=0

# 1. The tests of llc

for test in $FRAMES/*.mir; do
    name=$(basename $test .mir)
    grep '^# RUN: ' $test | sed -e 's/^# RUN: //' -e "s|%s|$test|g" > $OUT/$name.run
    if [ ! -s $OUT/$name.run ]; then
        continue
    fi
    if PATH="$(pwd)/$LLVM:$PATH" sh -e $OUT/$name.run > $OUT/$name.log 2>&1; then
        echo "passed: codegen/frames/$name.mir"
    else
        cat $OUT/$name.log
        echo "FAILED: codegen/frames/$name.mir"
        failed=1
    fi
done

# 2. On the emulator

# The assembly of llc as asa takes it: the instructions and the labels, with
# the comments, and the directives other than .globl, left out. A name that
# begins with a dot is a directive for asa, so the local labels of LLVM,
# `.LBB0_1`, become `_LBB0_1`.
to_asa() {
    awk '
        { sub(/[ \t]*#.*$/, "") }
        /^[ \t]*$/ { next }
        { gsub(/\.L/, "_L") }
        /^[ \t]*\.globl[ \t]/ { print ".global " $2; next }
        /^[ \t]*\.text[ \t]*$/ { print ".section .text"; next }
        /^[ \t]*\.zero[ \t]/ { for (i = 0; i < $2 / 4; i++) print "    .long 0"; next }
        /^[ \t]*[.A-Za-z_][A-Za-z0-9_.$]*:/ { print; next }
        /^[ \t]*\./ { next }
        { print }
    ' "$1" > "$2"
}

# compile NAME LLC-OPTIONS: llc writes the assembly, which asa assembles into
# NAME.o, and the object file NAME.llvm.o
compile() {
    name=$1
    shift
    $LLVM/llc -mtriple=alm -verify-machineinstrs "$@" $FRAMES/$name.mir \
        -o $OUT/$name.s 2> $OUT/$name.llc.log &&
    $LLVM/llc -mtriple=alm -verify-machineinstrs -filetype=obj "$@" \
        $FRAMES/$name.mir -o $OUT/$name.llvm.o 2>> $OUT/$name.llc.log &&
    to_asa $OUT/$name.s $OUT/$name.asa.s &&
    $ASA -c $OUT/$name.asa.s $OUT/$name.o 2> $OUT/$name.asa.log
}

# run NAME PARTS...: link the harness NAME.s with the parts and run it, once
# with the object files of asa (PART.o) and once with those of LLVM
# (PART.llvm.o). The two images must be equal.
run() {
    name=$1
    shift
    if ! $ASA -c $FRAMES/$name.s $OUT/$name.o; then
        echo "FAILED: $name (asa)"
        failed=1
        return
    fi
    for kind in asa llvm; do
        objs=""
        for part in "$@"; do
            if [ $kind = asa ]; then
                objs="$objs $OUT/$part.o"
                who=asa
            else
                objs="$objs $OUT/$part.llvm.o"
                who=LLVM
            fi
        done
        if ! $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$name.$kind.elf $OUT/$name.o $objs ||
           ! $ELF2FW $OUT/$name.$kind.elf $OUT/$name.$kind.bin; then
            echo "FAILED: $name (the link of the object files of $who)"
            failed=1
            return
        fi
        $REFTRACE -r -n 1000000 $OUT/$name.$kind.bin > $OUT/$name.$kind.log 2>&1
        status=$?
        if [ $status -ne 0 ]; then
            cat $OUT/$name.$kind.log
            echo "FAILED: $name on the emulator, from the object files of $who (status $status; r0 is the number of the check)"
            failed=1
            return
        fi
    done
    if cmp -s $OUT/$name.asa.bin $OUT/$name.llvm.bin; then
        echo "passed: $name on the emulator, $*, from the object files of asa and of LLVM, one image"
    else
        echo "FAILED: $name: the object files of asa and of LLVM run, but their images differ"
        failed=1
    fi
}

if compile spills -O2 -start-after=finalize-isel &&
   compile relax -start-before=prolog-epilog &&
   compile relax-all -start-before=prolog-epilog; then
    spills=$(grep -c 'Folded Spill' $OUT/spills.s)
    reloads=$(grep -c 'Folded Reload' $OUT/spills.s)
    echo "spills.mir at -O2: $spills spills and $reloads reloads"
    run frames-run spills relax
    run relax-run relax-all
else
    cat $OUT/*.llc.log $OUT/*.asa.log 2> /dev/null
    echo "FAILED: the programs of the emulator (llc or asa)"
    failed=1
fi

# 3. C, compiled by clang

for opt in -O0 -O2; do
    name=live40$opt
    if ! $LLVM/clang --target=alm $opt -fno-crash-diagnostics -S \
            $FRAMES/live40.c -o $OUT/$name.s 2> $OUT/$name.clang.log ||
       ! $LLVM/clang --target=alm $opt -fno-crash-diagnostics -c \
            $FRAMES/live40.c -o $OUT/$name.llvm.o 2>> $OUT/$name.clang.log ||
       ! to_asa $OUT/$name.s $OUT/$name.asa.s ||
       ! $ASA -c $OUT/$name.asa.s $OUT/$name.o 2> $OUT/$name.asa.log; then
        cat $OUT/$name.clang.log $OUT/$name.asa.log 2> /dev/null
        echo "FAILED: live40.c at $opt (clang or asa)"
        failed=1
        continue
    fi
    spills=$(grep -c 'Folded Spill' $OUT/$name.s)
    reloads=$(grep -c 'Folded Reload' $OUT/$name.s)
    echo "live40.c at $opt: $spills spills and $reloads reloads"
    cp $OUT/$name.o $OUT/live40.o
    cp $OUT/$name.llvm.o $OUT/live40.llvm.o
    run live40-run live40
done

for name in align8 vla8; do
    if $LLVM/clang --target=alm -O2 -fno-crash-diagnostics -S \
            $FRAMES/$name.c -o $OUT/$name.s 2> $OUT/$name.clang.log &&
       $LLVM/clang --target=alm -O2 -fno-crash-diagnostics -c \
            $FRAMES/$name.c -o $OUT/$name.llvm.o 2>> $OUT/$name.clang.log &&
       to_asa $OUT/$name.s $OUT/$name.asa.s &&
       $ASA -c $OUT/$name.asa.s $OUT/$name.o 2> $OUT/$name.asa.log; then
        run $name-run $name
    else
        cat $OUT/$name.clang.log $OUT/$name.asa.log 2> /dev/null
        echo "FAILED: $name.c at -O2 (clang or asa)"
        failed=1
    fi
done

vectors=$($LLVM/clang --target=alm -O2 -S -emit-llvm $FRAMES/digits.c -o - | grep -c ' x i')
if [ "$vectors" = 0 ] &&
   $LLVM/clang --target=alm -O2 -fno-crash-diagnostics -c $FRAMES/digits.c \
       -o $OUT/digits.o 2> $OUT/digits.clang.log; then
    echo "passed: digits.c at -O2: no vectors in the IR, and clang -c compiles it"
else
    grep -m 1 -E 'error|Assertion' $OUT/digits.clang.log
    echo "FAILED: digits.c at -O2 ($vectors lines of the IR with vectors)"
    failed=1
fi

exit $failed
