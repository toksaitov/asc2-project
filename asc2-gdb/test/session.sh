#!/bin/sh
#
# session.sh: the proof of the architecture alm in GDB: sessions of
# alm-elf-gdb against the emulator's debug server, asc_gdb, compared with
# the expected files of test/session/.
#
# Usage: test/session.sh, after `make` in asc2-gdb, with ../asc2-llvm built
#
# 1. `copy-xml.sh --check gdb`: the copies of the target description in
#    gdb/features/ equal the files of ../asc2-tools/gdbstub/.
# 2. session/frames.c is built by clang with -g at -O0 and at -O2, with
#    session/frames.s and the start file of the C suite, into firmware
#    images. GDB connects to asc_gdb through a pipe and runs
#    session/frames.gdb: the registers at reset, a breakpoint, `bt` through
#    three frames with their arguments, `finish` with the value, `print` of
#    a local, a global, a structure and an array, `step`, `next` and
#    `until`, a narrow value written by `return`, `finish` with a structure
#    returned through memory, `bt` from a C function named `handle_irq`,
#    from the prologue of `keep_registers` and from frames of GCC, `call`
#    of functions with three arguments, with a structure and with a 64-bit
#    result, and the end.
# 3. session/steps.gdb walks each build from main to the park one
#    instruction at a time, with a backtrace and the registers each frame
#    keeps for its caller at every step: once with GDB's unwinders as they
#    are, which take the call frame information, and once with that
#    unwinder turned off, so that the prologue analyser and the frame chain
#    unwind every frame at every instruction of a prologue, a body and an
#    epilogue. The two walks must print the same, and at the first
#    instruction of inner each must name the unwinders that it is meant to
#    use: the call frame information for the frames of C, the prologue
#    analyser for all of them.
# 4. session/traps.c is built by clang with -g at -O2, with
#    session/traps.s, whose entry of a system call is Linux's. traps.gdb
#    follows the program in user mode through each instruction of the entry
#    and stops in the handler. traps-core.gdb does the same with a
#    description of the core registers alone, session/core.xml, where the
#    interrupted sp is not known until the entry has saved the flags.
# 5. session/longjmp.c is built by clang with -g at -O0 and at -O2.
#    session/longjmp.gdb stops right after the load of `fp` in
#    `__builtin_longjmp`, where `bt` must still reach main through the
#    frames that the jump passes and the argument `buf` must keep the value
#    it had before the load, and again after the load of `sp`, where `bt`
#    must end at the function that jumps and GDB must find no frame base
#    for `buf`.
# 6. session/unavailable.c is built by clang with -g at -O2. GDB connects
#    to asc_gdb through session/unavailable.py, a proxy that reports r1
#    unavailable, and session/unavailable.gdb finishes a function that
#    returns a 64-bit value, whose high word is in r1: the value must be
#    unavailable, not shown with a high word of 0.
# 7. Rach2 is built by clang with -g at -O2, as `make clang-rach2` in
#    ../asc2-tests builds it, and boots under asc_gdb with its disk.
#    session/rach2.gdb stops in the timer's handler at an interrupt taken in
#    kernel mode, and `bt` crosses the frame that isr_entry saved into the
#    interrupted function. session/rach2-user.gdb stops there at an
#    interrupt taken in user mode.
#
# Each session must end with GDB's success, within its deadline, and its
# output must equal its expected file. The builds and the outputs are in a
# folder of their own under build/tmp, which the script removes when it
# exits. The script prints a line for each check, with the difference of a
# failed one, and exits with 1 when one has failed.

cd "$(dirname "$0")/.." || exit 1

LLVM=../asc2-llvm/build
GDB=build/bin/alm-elf-gdb
ASC_GDB=../asc2-tools/gdbstub/asc_gdb
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
TESTS=test/session
# The machine's bounds on retired instructions: far more than each session
# takes, so that a server whose program runs away stops by itself
FRAMES_BOUND=1000000
RACH2_BOUND=100000000

failed=0

pass()
{
    echo "passed: $1"
}

fail()
{
    echo "FAILED: $1"
    failed=1
}

# compare NAME OUTPUT EXPECT: the output of a session against its file
compare()
{
    if cmp -s "$3" "$2"; then
        pass "$1"
    else
        fail "$1 (the output differs from $3)"
        diff "$3" "$2" | head -40
    fi
}

# debug NAME SECONDS OUTPUT ARGUMENTS...: runs GDB in batch mode with the
# arguments, its output in OUTPUT. A batch session ends with an error when
# a command of its script fails. Fails NAME and returns 1 when GDB does not
# end with success within SECONDS.
debug()
{
    debug_check=$1
    debug_seconds=$2
    debug_output=$3
    shift 3
    timeout "$debug_seconds" "$GDB" -nx -batch "$@" > "$debug_output" 2>&1
    debug_status=$?
    if [ $debug_status -eq 0 ]; then
        return 0
    elif [ $debug_status -eq 124 ]; then
        fail "$debug_check (GDB did not end within $debug_seconds s)"
    else
        fail "$debug_check (GDB exited with $debug_status)"
    fi
    tail -20 "$debug_output"
    return 1
}

# owners WALK: the unwinder that took each frame in GDB's log of a walk
owners()
{
    sed -n -e 's/.*frame_unwind_find_by_frame: this_frame=\([0-9]*\).*/frame \1/p' \
        -e 's/.*trying unwinder "\([^"]*\)".*/\1/p' \
        -e 's/.*frame_unwind_try_unwinder: yes.*/yes/p' "$1" |
    awk '/^frame / { frame = $2 } /^yes$/ { print "frame " frame ": " name; next } { name = $0 }'
}

for tool in "$GDB" "$LLVM/bin/clang"; do
    if [ ! -x "$tool" ]; then
        echo "FAILED: $tool is not built; run make in its directory first"
        exit 1
    fi
done

mkdir -p "$PWD/build/tmp" || exit 1
# A signal while mktemp runs is held until the shell has the path to
# remove; mktemp itself ignores it.
OUT=
held=
trap '[ -z "$OUT" ] || rm -rf "$OUT"' EXIT
trap 'held=1' HUP INT TERM
OUT=$(trap '' HUP INT TERM; mktemp -d "$PWD/build/tmp/session.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1

for dir in ../asc2-tools/gdbstub ../asc2-tools/elf2fw ../asc2-assembler; do
    if ! make -s -C "$dir" > "$OUT/tools.log" 2>&1; then
        cat "$OUT/tools.log"
        echo "FAILED: make in $dir"
        exit 1
    fi
done

# 1. The target description
if sh ../asc2-tools/gdbstub/copy-xml.sh --check gdb; then
    pass "copy-xml.sh --check gdb: the description in gdb/features/ is current"
else
    fail "copy-xml.sh --check gdb"
fi

# build NAME LEVEL OBJECTS...: links the start file, the C file NAME.c of
# test/session built at LEVEL and the objects into NAME-LEVEL.elf and its
# firmware image. clang runs in the folder of the source, so the debug
# information names the file `NAME.c`.
build()
{
    build_out=$OUT/$1-$2
    (cd "$TESTS" && ../../$LLVM/bin/clang --target=alm -ffreestanding -g -$2 \
        -c -o "$build_out.o" $1.c) || return 1
    shift 2
    "$LLVM/bin/clang" --target=alm -nostdlib -Wl,-T,$LLVM/../test/link/firmware.ld \
        -o "$build_out.elf" "$OUT/start.o" "$build_out.o" "$@" &&
    "$ELF2FW" "$build_out.elf" "$build_out.bin"
}

# remote NAME: the command of GDB that starts the server on NAME.bin
remote()
{
    echo "target remote | $ASC_GDB -n $FRAMES_BOUND -o $OUT/$1.console $OUT/$1.bin"
}

"$ASA" -c ../asc2-tests/c/start.s "$OUT/start.o" || exit 1
for source in frames traps; do
    "$LLVM/bin/clang" --target=alm -c -o "$OUT/$source-s.o" "$TESTS/$source.s" || exit 1
done

# 2. frames.c at -O0 and at -O2
for level in O0 O2; do
    name=frames-$level
    build frames $level "$OUT/frames-s.o" || exit 1
    check="frames.c at -$level: breakpoint, bt, finish, print, step, next, until, return, frames of GCC and of assembly, call"
    if debug "$check" 120 "$OUT/$name.out" -ex "file $OUT/$name.elf" \
        -ex "$(remote $name)" -x "$TESTS/frames.gdb"; then
        compare "$check" "$OUT/$name.out" "$TESTS/$name.expect"
    fi
done

# 3. The walks, with and without the unwinder of the call frame information
for level in O0 O2; do
    name=frames-$level
    check="frames.c at -$level: the prologue analyser and the frame chain unwind as the call frame information does"
    ok=1
    for unwind in cfi frames; do
        if [ $unwind = cfi ]; then
            command="echo"
            frame=dwarf2
        else
            command="maint frame-unwinder disable -name dwarf2"
            frame="alm prologue"
        fi
        walk=$OUT/$name-$unwind
        debug "$check ($unwind)" 600 "$walk.walk" -ex "file $OUT/$name.elf" \
            -ex "$(remote $name)" -ex "$command" -x "$TESTS/steps.gdb" || ok=0
        owners "$walk.walk" > "$walk.owners"
        grep -v '\[frame\] ' "$walk.walk" > "$walk.steps"
        # inner, middle, outer and main, then _start, which has no call
        # frame information
        printf 'frame %d: %s\n' 0 "$frame" 1 "$frame" 2 "$frame" 3 "$frame" \
            4 "alm prologue" > "$walk.owners.expect"
        if ! cmp -s "$walk.owners.expect" "$walk.owners"; then
            fail "$check (the unwinders of the walk $unwind at inner)"
            diff "$walk.owners.expect" "$walk.owners"
            ok=0
        fi
    done
    [ $ok = 1 ] || continue
    steps=$(sed -n 's/^\([0-9][0-9]*\) steps$/\1/p' "$OUT/$name-cfi.steps")
    if [ -n "$steps" ] && [ "$steps" -gt 0 ] && cmp -s "$OUT/$name-cfi.steps" "$OUT/$name-frames.steps"; then
        pass "$check at each of $steps steps"
    else
        fail "$check (the walks differ or did not run)"
        diff "$OUT/$name-cfi.steps" "$OUT/$name-frames.steps" | head -40
    fi
done

# 4. The traps of Linux, with the whole description and with the core alone
name=traps-O2
build traps O2 "$OUT/traps-s.o" || exit 1
check="traps.c: Linux's entry of a system call made in user mode"
if debug "$check" 120 "$OUT/traps.out" -ex "file $OUT/$name.elf" \
    -ex "$(remote $name)" -x "$TESTS/traps.gdb"; then
    compare "$check" "$OUT/traps.out" "$TESTS/traps.expect"
fi
check="traps.c with the core registers alone: no interrupted sp before the flags are saved"
if debug "$check" 120 "$OUT/traps-core.out" -ex "file $OUT/$name.elf" \
    -ex "set tdesc filename $TESTS/core.xml" \
    -ex "$(remote $name)" -x "$TESTS/traps-core.gdb"; then
    compare "$check" "$OUT/traps-core.out" "$TESTS/traps-core.expect"
fi

# 5. The backtrace in the middle of a longjmp
for level in O0 O2; do
    name=longjmp-$level
    build longjmp $level || exit 1
    check="longjmp.c at -$level: bt and buf after the longjmp has loaded fp and after it has loaded sp"
    if debug "$check" 120 "$OUT/$name.out" -ex "file $OUT/$name.elf" \
        -ex "$(remote $name)" -x "$TESTS/longjmp.gdb"; then
        compare "$check" "$OUT/$name.out" "$TESTS/$name.expect"
    fi
done

# 6. A result whose high word the server cannot read
name=unavailable-O2
build unavailable O2 || exit 1
check="unavailable.c at -O2: finish shows a 64-bit result as unavailable when r1 is"
if debug "$check" 120 "$OUT/unavailable.out" -ex "file $OUT/$name.elf" \
    -ex "target remote | python3 -I $TESTS/unavailable.py $ASC_GDB -n $FRAMES_BOUND -o $OUT/$name.console $OUT/$name.bin" \
    -x "$TESTS/unavailable.gdb"; then
    compare "$check" "$OUT/unavailable.out" "$TESTS/unavailable.expect"
fi

# 7. Rach2
if ! make -C ../asc2-tests clang-rach2 \
    CLANG="$(cd "$LLVM/bin" && pwd)/clang --target=alm -O2 -ffreestanding -g" \
    CLANG_BUILD_DIR="$OUT/clang" > "$OUT/rach2.log" 2>&1; then
    tail -20 "$OUT/rach2.log"
    echo "FAILED: the build of Rach2 with -g"
    exit 1
fi
rach2=$OUT/clang/rach2
for session in rach2 rach2-user; do
    if [ $session = rach2 ]; then
        check="Rach2 at -O2: bt from the timer's handler through the trap frame into the interrupted function"
    else
        check="Rach2 at -O2: the interrupted sp of a trap in user mode"
    fi
    if debug "$check" 300 "$OUT/$session.out" -ex "file $rach2/rach2.elf" \
        -ex "target remote | $ASC_GDB -n $RACH2_BOUND -d $rach2/system.img -o $OUT/$session.console $rach2/rach2.bin" \
        -x "$TESTS/$session.gdb"; then
        compare "$check" "$OUT/$session.out" "$TESTS/$session.expect"
    fi
done

exit $failed
