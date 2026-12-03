#!/bin/sh
#
# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# run.sh: the cases of the Linux kernel's C that the Alm compiler failed on,
# each reduced to the smallest C that shows the failure.
#
# Usage: test/kernel/run.sh, in asc2-llvm after `make`
#
# Each .c file of test/kernel/ names the kernel's file it comes from and the
# failure it showed. Its `RUN:` lines are run with `%s` the file and the
# programs of build/bin first in PATH; the case passes when they exit with 0.
# The files it makes are in build/test/kernel. It prints a line for each case
# and exits with 1 when one has failed.

LLVM=build/bin
TESTS=test/kernel
OUT=build/test/kernel

cd "$(dirname "$0")/../.." || exit 1

for tool in clang FileCheck not; do
    if [ ! -x $LLVM/$tool ]; then
        echo "FAILED: $LLVM/$tool is not built; run make first"
        exit 1
    fi
done

mkdir -p $OUT
failed=0
count=0

for test in $TESTS/*.c; do
    name=$(basename $test .c)
    grep '^// RUN: ' $test | sed -e 's|^// RUN: ||' -e "s|%s|$test|g" \
        -e "s|%t|$OUT/$name|g" > $OUT/$name.run
    if [ ! -s $OUT/$name.run ]; then
        echo "FAILED: kernel/$name.c has no RUN line"
        failed=1
        continue
    fi
    count=$((count + 1))
    if PATH="$(pwd)/$LLVM:$PATH" sh -e $OUT/$name.run > $OUT/$name.log 2>&1; then
        echo "passed: kernel/$name.c"
    else
        tail -20 $OUT/$name.log
        echo "FAILED: kernel/$name.c"
        failed=1
    fi
done

if [ $failed -ne 0 ]; then
    echo "FAILED: kernel cases"
    exit 1
fi
echo "passed: $count kernel cases"
