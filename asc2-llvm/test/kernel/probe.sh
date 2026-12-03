#!/bin/sh
#
# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# probe.sh: the common directories of the Linux kernel compiled for Alm with
# the clang of asc2-llvm.
#
# Usage: test/kernel/probe.sh [CONFIG...], in asc2-llvm after `make`
#
# LINUX names the kernel's tree with arch/alm in it, as `make tree` in
# asc2-linux leaves it; the default is that tree beside this
# directory. For each configuration, tinyconfig when none is given, the
# kernel is configured in build/test/kernel/CONFIG and kernel/, mm/, fs/,
# lib/, init/, drivers/base/ and drivers/tty/ are compiled with `make -k`.
# HOSTCC is gcc: the clang here has the default triple alm and no other
# target, so it cannot build the kernel's host programs. JOBS is 6 unless
# the environment gives another. The script prints the objects
# compiled, the warnings and the errors of each configuration, and exits
# with 1 when a file did not compile; the log is build/test/kernel/CONFIG.log.

LLVM=build/bin
OUT=build/test/kernel
JOBS=${JOBS:-6}
DIRS="kernel/ mm/ fs/ lib/ init/ drivers/base/ drivers/tty/"

cd "$(dirname "$0")/../.." || exit 1
LINUX=${LINUX:-$(ls -d ../asc2-linux/build/linux-* 2> /dev/null | head -1)}

if [ ! -x $LLVM/clang ]; then
    echo "FAILED: $LLVM/clang is not built; run make first"
    exit 1
fi
if [ ! -f "$LINUX/arch/alm/Kconfig" ]; then
    echo "FAILED: no kernel tree with arch/alm; run make tree in asc2-linux or set LINUX"
    exit 1
fi

mkdir -p $OUT
failed=0
for config in ${*:-tinyconfig}; do
    o=$(pwd)/$OUT/$config
    log=$OUT/$config.log
    kmake="make -C $LINUX ARCH=alm LLVM=$(pwd)/$LLVM/ HOSTCC=gcc HOSTCXX=g++ O=$o"
    if ! $kmake $config > $log 2>&1; then
        tail -20 $log
        echo "FAILED: $config does not configure"
        failed=1
        continue
    fi
    $kmake -k -j$JOBS $DIRS >> $log 2>&1
    status=$?
    objects=$(grep -cE '^ +(CC|AS) ' $log)
    warnings=$(grep -c 'warning:' $log)
    errors=$(grep -c 'error:' $log)
    grep 'error:' $log | sed "s|^$LINUX/||" | sort | uniq -c | sort -rn | head -20
    if [ $status -ne 0 ] || [ $errors -ne 0 ]; then
        echo "FAILED: $config: $objects objects, $warnings warnings, $errors errors"
        failed=1
    else
        echo "passed: $config: $objects objects, $warnings warnings, $errors errors"
    fi
done
exit $failed
