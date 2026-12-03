#!/bin/sh
# Checks the parts of clang for Alm that work before any code is generated:
# the C types and the macros, the calling convention as clang hands it to
# LLVM, and the commands of the driver. The files with the checks are in
# `clang/`.
#
#     sh test/clang.sh
#
# The script needs `make` in this directory to have built `build/bin`.

cd "$(dirname "$0")/.." || exit 1

BIN=build/bin
CLANG="$BIN/clang --target=alm"

fail()
{
    echo "FAILED: clang/$1"
    exit 1
}

# The scratch of the script, which it removes on every exit
TMP=build/test/clang
rm -rf $TMP
mkdir -p $TMP
trap 'rm -rf $TMP' EXIT
trap 'exit 1' HUP INT TERM

$CLANG -fsyntax-only -Wall -Werror test/clang/types.c || fail types
echo "passed: clang/types"

$CLANG -O1 -S -emit-llvm -o - test/clang/abi.c | $BIN/FileCheck test/clang/abi.c || fail abi
echo "passed: clang/abi"

# The builtins of the dot-product unit, and the registers that clang refuses
$CLANG -O1 -S -emit-llvm -o - test/clang/array.c | $BIN/FileCheck test/clang/array.c || fail array
for bad in 3 7 VAR; do
    if $CLANG -fsyntax-only -DBAD$bad test/clang/array.c 2> $TMP/array.err; then
        fail "array (BAD$bad compiles)"
    fi
    $BIN/FileCheck --check-prefix=ERR$bad test/clang/array.c < $TMP/array.err || fail "array (BAD$bad)"
done
echo "passed: clang/array"

# `__builtin_setjmp` and `__builtin_longjmp`
$CLANG -O1 -S -emit-llvm -o - test/clang/sjlj.c | $BIN/FileCheck test/clang/sjlj.c || fail sjlj
echo "passed: clang/sjlj"

# `-###` prints the commands and runs none, but the driver wants its input
# files to exist: they are empty files in a directory that the script makes.
touch $TMP/main.c $TMP/start.s $TMP/start.o $TMP/main.o

check_driver()
{
    prefix=$1
    shift
    $CLANG -'###' "$@" 2>&1 | $BIN/FileCheck --check-prefix="$prefix" test/clang/driver.txt || fail "driver ($prefix)"
}

check_driver CC1 -c $TMP/main.c
check_driver NOFS -fno-function-sections -c $TMP/main.c
check_driver AS -c $TMP/start.s
check_driver LINK -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000 -o program.elf $TMP/start.o $TMP/main.o
check_driver NOLIB -nostdlib -T kernel.lds -o program.elf $TMP/start.o $TMP/main.o
check_driver LONG -mlong-calls -c $TMP/main.c
echo "passed: clang/driver"
