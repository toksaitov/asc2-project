#!/bin/sh
# Checks the runtime library on the emulator, in five parts.
#
# 1. lib/integer: TinyCC compiles the files of `lib/` and `test/lib/integer.c`,
#    which calls their functions by their names, and the output of the
#    program must equal the output of the same file built for this computer
#    with `test/lib/integer_host.c`. A second run links
#    `test/lib/memcpy_down.c`, a `memcpy` that copies from the last byte
#    down, in place of the library's, so that `memmove` must give it only
#    areas apart.
# 2. lib/float: clang compiles `test/lib/float.c` at -O0 and at -O2, and
#    `ld.lld` links it with the runtime library of `make`, whose functions
#    for `float` and `double` are those of compiler-rt. The output must equal
#    the output of the same file built for this computer, whose processor
#    computes the operations itself.
# 3. lib/complex: clang compiles `test/lib/complex.c` at -O0 and at -O2 in
#    the same way, and it multiplies and divides complex numbers with the
#    functions `__mulsc3`, `__muldc3`, `__divsc3` and `__divdc3` of
#    compiler-rt. The output must equal the output of the same file built
#    for this computer with the same four files of compiler-rt, and both
#    builds must get the few results that the program fixes.
# 4. lib/atomic: clang compiles `test/lib/atomic.c` at -O0 and at -O2 in the
#    same way, and its atomic operations are calls of `__atomic_*` in the
#    library. The output must equal the output of the same file built for
#    this computer.
# 5. lib/atomic_irq: clang compiles `test/lib/atomic_irq.c` at -O0 and at
#    -O2, whose timer raises its request at each instruction of each atomic
#    operation in turn, and its handler changes the same objects. The
#    handler must never be entered between the `cli` and the `sti` of an
#    operation, a request must have waited for each `sti`, a
#    compare-and-exchange that fails must copy the object back, and the
#    totals must count every 1 added. The program must end with no check
#    failed.
#
#     sh test/lib.sh
#
# The script builds the tools that it needs, except clang and the library:
# the parts after the first run after `make`.

cd "$(dirname "$0")/.." || exit 1

TESTS=../asc2-tests
TCC=../asc2-tcc/build/tcc
ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace
LLVM=build/bin
RT=build/lib/clang/23/lib/alm/libclang_rt.builtins.a
RT_SRC=build/llvm-project-$(sed -n "s/^VERSION=//p" Makefile).src/compiler-rt/lib/builtins

# The longest run of the program, in instructions
MAX_RETIRED=50000000

OUT=build/test/lib
rm -rf $OUT
mkdir -p $OUT
trap 'rm -rf $OUT' EXIT
trap 'exit 1' HUP INT TERM

fail()
{
    echo "FAILED: lib/$1"
    trap - EXIT
    exit 1
}

make -s -C $TESTS tcc elf2fw $ASA $REFTRACE > $OUT/tools.log 2>&1 || { cat $OUT/tools.log; fail "integer (the tools do not build)"; }

# The machine: the first instructions and the console of the C suite, the
# program, and the library, with the addresses of a firmware image.
$ASA -c $TESTS/c/start.s $OUT/start.o || fail integer
$ASA -c $TESTS/c/console.s $OUT/console.o || fail integer
objs=""
for src in test/lib/integer.c $TESTS/c/out.c lib/division.c lib/llong.c \
           lib/memcpy.c lib/memmove.c lib/memset.c lib/memcmp.c; do
    obj=$OUT/$(basename $src .c).o
    $TCC -Wall -Werror -I $TESTS/c -c -o $obj $src || fail integer
    objs="$objs $obj"
done
$TCC -nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000 -o $OUT/integer.elf $OUT/start.o $objs $OUT/console.o || fail integer
$ELF2FW $OUT/integer.elf $OUT/integer.bin || fail integer
$TCC -Wall -Werror -c -o $OUT/memcpy_down.o test/lib/memcpy_down.c || fail integer
objs_down=$(echo "$objs" | sed "s|$OUT/memcpy.o|$OUT/memcpy_down.o|")
$TCC -nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000 -o $OUT/integer_down.elf $OUT/start.o $objs_down $OUT/console.o || fail integer_down
$ELF2FW $OUT/integer_down.elf $OUT/integer_down.bin || fail integer_down

# This computer
cc -std=c11 -O0 -fwrapv -fno-strict-aliasing -Wall -Wextra -I $TESTS/c -o $OUT/integer.host \
    test/lib/integer.c test/lib/integer_host.c $TESTS/c/out.c $TESTS/c/host.c || fail integer
$OUT/integer.host > $OUT/integer.expect || fail integer

for name in integer integer_down; do
    $REFTRACE -q -r -n $MAX_RETIRED -o $OUT/$name.out $OUT/$name.bin 2> $OUT/$name.log
    status=$?
    if [ $status -ne 0 ]; then
        cat $OUT/$name.log
        fail "$name (status $status)"
    fi
    if ! cmp -s $OUT/integer.expect $OUT/$name.out; then
        echo "Compare $OUT/integer.expect and $OUT/$name.out"
        fail "$name (the output differs from the output of the build on this computer)"
    fi
    echo "passed: lib/$name ($(wc -l < $OUT/$name.out | tr -d ' ') lines)"
done

# The floating-point functions, called by the code of clang. The processor of
# this computer must not join a multiplication and an addition into one
# operation, which rounds once.
if [ ! -x $LLVM/clang ] || [ ! -x $LLVM/ld.lld ] || [ ! -f $RT ]; then
    fail "float (clang or $RT is not built; run make first)"
fi
cc -std=c11 -O0 -ffp-contract=off -Wall -Wextra -I $TESTS/c -o $OUT/float.host \
    test/lib/float.c $TESTS/c/out.c $TESTS/c/host.c || fail float
$OUT/float.host > $OUT/float.expect || fail float

for level in -O0 -O2; do
    name=float$level
    $LLVM/clang --target=alm $level -ffreestanding -Wall -Werror -I $TESTS/c -c -o $OUT/$name.o test/lib/float.c || fail $name
    $LLVM/clang --target=alm $level -ffreestanding -Wall -Werror -I $TESTS/c -c -o $OUT/out$level.o $TESTS/c/out.c || fail $name
    $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$name.elf $OUT/start.o $OUT/$name.o $OUT/out$level.o $OUT/console.o $RT || fail $name
    $ELF2FW $OUT/$name.elf $OUT/$name.bin || fail $name

    $REFTRACE -q -r -n $MAX_RETIRED -o $OUT/$name.out $OUT/$name.bin 2> $OUT/$name.log
    status=$?
    if [ $status -ne 0 ]; then
        cat $OUT/$name.log
        fail "$name (status $status)"
    fi
    if ! cmp -s $OUT/float.expect $OUT/$name.out; then
        echo "Compare $OUT/float.expect and $OUT/$name.out"
        fail "$name (the output differs from the output of the build on this computer)"
    fi
    echo "passed: lib/$name ($(wc -l < $OUT/$name.out | tr -d ' ') lines)"
done

# The products and quotients of complex numbers. C does not fix how a
# quotient is computed: for some of these numbers the library of the
# compiler of this computer gives another last bit, the other sign of a
# zero, or an infinity or a NaN where compiler-rt does not. So this computer
# builds the same files of compiler-rt as the runtime library. A fault in
# them would pass that comparison, so the program also returns the number of
# the first result of its own fixed list that it misses, on either computer.
cc -std=c11 -O0 -ffp-contract=off -Wall -Wextra -I $TESTS/c -o $OUT/complex.host \
    test/lib/complex.c $TESTS/c/out.c $TESTS/c/host.c \
    $RT_SRC/mulsc3.c $RT_SRC/muldc3.c $RT_SRC/divsc3.c $RT_SRC/divdc3.c || fail complex
$OUT/complex.host > $OUT/complex.expect || fail "complex (status $? on this computer)"

for level in -O0 -O2; do
    name=complex$level
    $LLVM/clang --target=alm $level -ffreestanding -Wall -Werror -I $TESTS/c -c -o $OUT/$name.o test/lib/complex.c || fail $name
    $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$name.elf $OUT/start.o $OUT/$name.o $OUT/out$level.o $OUT/console.o $RT || fail $name
    $ELF2FW $OUT/$name.elf $OUT/$name.bin || fail $name

    $REFTRACE -q -r -n $MAX_RETIRED -o $OUT/$name.out $OUT/$name.bin 2> $OUT/$name.log
    status=$?
    if [ $status -ne 0 ]; then
        cat $OUT/$name.log
        fail "$name (status $status)"
    fi
    if ! cmp -s $OUT/complex.expect $OUT/$name.out; then
        echo "Compare $OUT/complex.expect and $OUT/$name.out"
        fail "$name (the output differs from the output of the build on this computer)"
    fi
    echo "passed: lib/$name ($(wc -l < $OUT/$name.out | tr -d ' ') lines)"
done

# The atomic functions. Clang warns that each atomic operation is a call.
cc -std=c11 -O0 -Wall -Wextra -I $TESTS/c -o $OUT/atomic.host \
    test/lib/atomic.c $TESTS/c/out.c $TESTS/c/host.c -latomic || fail atomic
$OUT/atomic.host > $OUT/atomic.expect || fail atomic

for level in -O0 -O2; do
    name=atomic$level
    $LLVM/clang --target=alm $level -ffreestanding -Wall -Werror -Wno-atomic-alignment -I $TESTS/c -c -o $OUT/$name.o test/lib/atomic.c || fail $name
    $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$name.elf $OUT/start.o $OUT/$name.o $OUT/out$level.o $OUT/console.o $RT || fail $name
    $ELF2FW $OUT/$name.elf $OUT/$name.bin || fail $name

    $REFTRACE -q -r -n $MAX_RETIRED -o $OUT/$name.out $OUT/$name.bin 2> $OUT/$name.log
    status=$?
    if [ $status -ne 0 ]; then
        cat $OUT/$name.log
        fail "$name (status $status)"
    fi
    if ! cmp -s $OUT/atomic.expect $OUT/$name.out; then
        echo "Compare $OUT/atomic.expect and $OUT/$name.out"
        fail "$name (the output differs from the output of the build on this computer)"
    fi
    echo "passed: lib/$name ($(wc -l < $OUT/$name.out | tr -d ' ') lines)"
done

# The atomic functions with the timer interrupting them. The program
# returns the number of the check that has failed, or 0. The size of each
# function that holds interrupts off bounds the search for its `cli` and
# `sti`.
sizes=""
for fn in fetch_add_4 fetch_add_8 load compare_exchange; do
    size=$($LLVM/llvm-nm -S $RT | awk -v sym=__atomic_$fn '$4 == sym { print $2; exit }')
    [ -n "$size" ] || fail "atomic_irq (no size of __atomic_$fn in $RT)"
    sizes="$sizes -DSIZE_$(echo $fn | tr a-z A-Z)=0x$size"
done
for level in -O0 -O2; do
    name=atomic_irq$level
    $LLVM/clang --target=alm $level -ffreestanding -Wall -Werror -Wno-atomic-alignment $sizes -c -o $OUT/$name.o test/lib/atomic_irq.c || fail $name
    $LLVM/ld.lld -T test/link/firmware.ld -o $OUT/$name.elf $OUT/start.o $OUT/$name.o $RT || fail $name
    $ELF2FW $OUT/$name.elf $OUT/$name.bin || fail $name

    $REFTRACE -q -r -n $MAX_RETIRED $OUT/$name.bin 2> $OUT/$name.log
    status=$?
    if [ $status -ne 0 ]; then
        cat $OUT/$name.log
        fail "$name (status $status)"
    fi
    echo "passed: lib/$name"
done
