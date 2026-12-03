#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# run.sh: the execution tests of GCC's torture suite on Alm. Every program
# of gcc.c-torture/execute of GCC 16.2.0, with ieee/ and builtins/, is
# built at -O0 and at -O2 and run on the emulator; it checks itself and
# calls `abort` when a result is wrong.
#
# Usage: CC=clang sh test/torture/run.sh, or CC=gcc, in asc2-gcc after
#        `make` in ../asc2-llvm, and for GCC `make` here with its libgcc.
#        JOBS (2) programs run at once.
#
# CC names the compiler: clang is `clang --target=alm` with the runtime
# library of clang, gcc is `alm-elf-gcc` with libgcc. When the one named is
# not built, the runner says so and stops; it takes no other in its place.
#
# dg.py reads the `dg-` lines and the `.x` file of each program and prints
# the plan: the flags of each run, or the reason it is skipped, from a
# named list: a hosted C library, the math library, a target requirement
# the platform lacks, or, with clang, a GNU extension clang lacks. A run is
# skipped for the first two also when the compiler or the link fails for
# headers and functions of hosted.list alone, and for the last when clang
# stops with one of the messages of EXTENSIONS below or the link misses
# builtins of GCC alone, which clang took for functions.
#
# A program is linked by `ld.lld` and laid out by hunt.ld of asc2-llvm:
# start.s, which passes the result of `main` to `exit`; the objects of the
# program; lib.c, a small `abort` and `exit`; libc.c of the hunt, built
# at the same level, for the rest of the C library; console.s of the C
# suite; and the runtime library. The emulator with 8 MB of RAM runs it for
# at most BOUND instructions, times the program's `dg-timeout-factor`.
# `exit(0)` and a return of 0 from `main` pass; a compiler or link failure,
# `abort`, any other status, a fault or no end fail. With clang, a failure
# that clang.list names, one that clang gives on every target, is expected,
# and each run of the list must end as it says. A link that fails for
# undefined symbols alone names them, each whole.
#
# A run that ends in `abort` names the check that failed, since most
# programs call `abort` from several: `abort after FILE:LINE` gives the line
# of the last conditional jump before it, and `abort at FILE:LINE` the line
# it came from when no check ran since `main` began. A longjmp before them
# is named too, from the line of the jump to that of the `__builtin_setjmp`
# it came back to. site() finds them from the last instructions of the run,
# which asc_reftrace writes into the file `last`.
#
# Before the programs, the runner runs those of planted/: a compiler
# failure, a link that misses two symbols, one that misses a builtin of GCC
# and a function, an `abort` from the second of two checks, one on the
# second return from `__builtin_setjmp`, one on the first return from
# another after a longjmp to the first, and a wrong result must each fail
# as `expect` says, and `exit(0)` must pass. Then those of fixed/, each
# reduced from a failure that the runs found and that was fixed, must pass
# at both levels. Each run of the torture tests prints a line to the log
# of the runner; the runner prints all but the passes and the counts of
# each level.
#
# Each start of the runner has a scratch directory of its own,
# build/tmp/torture/CC.XXXXXX, which it gives to the runs that xargs
# starts, so that two runners at once never remove each other's files. The
# files of a run are removed when it passes. The directory is removed when
# the runner passes, is stopped, or fails before its runs; when a run fails,
# the directory stays with the logs and the files of the runs that did not
# pass, and the runner names it.

# top is the physical path, as the compilers write it into the debug
# information.
cd "$(dirname "$0")/../.." || exit 1
top=$(pwd -P)

LLVM=../asc2-llvm/build/bin
HUNT=../asc2-llvm/test/hunt
TORTURE=test/torture
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw_8m
REFTRACE=../asc2-tools/reftrace/asc_reftrace_8m
EXECUTE=build/gcc-16.2.0/gcc/testsuite/gcc.c-torture/execute
JOBS=${JOBS:-2}
BOUND=1000000000

# The messages, as patterns of grep, with which clang refuses an extension
# of GNU C that it does not implement: nested functions, an array of
# variable length in a structure, a static initializer of a flexible array
# member, builtins of GCC, and operations of GCC's vector extension.
EXTENSIONS="function definition is not allowed here
'variable length array in structure' extension will never be supported
initialization of flexible array member is not allowed
use of unknown builtin
use of undeclared identifier '__builtin_
address of vector element requested
(vector of [0-9]* '[a-z ]*' values)"

# The compiler and the scratch directory are parameters of the runs that
# xargs starts too. CC itself is unset, since the Makefiles this script runs
# read it.
if [ "$1" = one ]; then
    compiler=$2 OUT=$3 xargs_run=1
    shift 3
else
    compiler=$CC OUT= xargs_run=0
fi
unset CC

# GCC quotes a name in ASCII only in the C locale, where hosted() finds it.
export LC_ALL=C

case $compiler in
clang)
    # Clang compiles freestanding C for Alm unless told otherwise; the
    # programs are hosted C, as GCC's testsuite builds them.
    ALM="$LLVM/clang --target=alm"
    HOSTED=-fhosted
    RT=../asc2-llvm/build/lib/clang/23/lib/alm/libclang_rt.builtins.a
    ;;
gcc)
    ALM=build/install/bin/alm-elf-gcc
    HOSTED=
    RT=
    if [ -x $ALM ]; then
        RT=$($ALM -print-libgcc-file-name)
    fi
    ;;
*)
    echo "Usage: CC=clang sh test/torture/run.sh, or CC=gcc"
    exit 1
    ;;
esac
LIB=$OUT/lib

# One run

# remove DIR: remove the files of a run by their absolute path
remove() {
    rm -rf "$top/$1"
}

# extension LOG: the first line of LOG that matches EXTENSIONS, when the
# compiler is clang
extension() {
    if [ $compiler = clang ] && echo "$EXTENSIONS" | grep -q -f - $1; then
        echo "$EXTENSIONS" | grep -f - $1 | head -1 | sed -e 's/^.*error: //'
    fi
}

# hosted LOG: the reason to skip a run whose compiler or link failed for
# names of hosted.list alone, with the names: the headers that the compiler
# did not find, the functions that it found undeclared, and those that the
# link found missing; nothing when anything else failed. The first message
# of each pair is clang's, the second GCC's.
hosted() {
    names=$(sed -n \
        -e "s/.*fatal error: '\([a-z/]*\.h\)' file not found.*/\1/p" \
        -e "s/.*fatal error: \([a-z/]*\.h\): No such file or directory.*/\1/p" \
        -e "s/.*error: call to undeclared function '\([A-Za-z0-9_]*\)'.*/\1/p" \
        -e "s/.*error: implicit declaration of function '\([A-Za-z0-9_]*\)'.*/\1/p" \
        -e 's/.*undefined symbol: //p' $1 | sort -u)
    errors=$(grep -c -e 'error: ' -e 'error in backend' $1)
    found=$(grep -c -e "fatal error: '.*' file not found" \
        -e "fatal error: .*: No such file or directory" \
        -e "error: call to undeclared function" \
        -e "error: implicit declaration of function" \
        -e 'undefined symbol: ' $1)
    if [ -z "$names" ] || [ $errors -ne $found ]; then
        return
    fi
    reason=
    for name in $names; do
        kind=$(awk -v name=$name '/^# / { kind = $0 } $1 == name { print kind }' $TORTURE/hosted.list)
        case $kind in
        "# The math library") reason=math ;;
        "# A hosted C library") [ "$reason" = math ] || reason=hosted ;;
        *) return ;;
        esac
    done
    names=$(echo $names | sed -e 's/ /, /g')
    case $reason in
    math) echo "the math library: $names" ;;
    hosted) echo "a hosted C library: $names" ;;
    esac
}

# undefined LOG: the symbols that the link of LOG did not find, each as
# the message gives it to the end of its line, when the link failed for
# them alone; nothing when anything else failed
undefined() {
    if [ $(grep -c 'error: ' $1) -eq $(grep -c 'error: undefined symbol: ' $1) ]; then
        sed -n -e 's/.*error: undefined symbol: //p' $1 | sort -u |
            awk '{ printf "%s%s", (NR > 1 ? ", " : ""), $0 } END { print "" }'
    fi
}

# builtins LOG: the builtins of GCC that the link of LOG did not find, when
# the link failed for them alone; nothing when anything else failed. clang
# makes a call of a builtin of GCC it does not know, when the flags of the
# runner let it pass, and no library has a function of that name.
builtins() {
    if [ $(grep -c 'error: ' $1) -eq $(grep -c 'error: undefined symbol: __builtin_' $1) ]; then
        sed -n -e 's/.*error: undefined symbol: \(__builtin_.*\)/\1/p' $1 | sort -u
    fi
}

# fail NAME LEVEL OUTCOME [LOG]: print a run that failed, and the log
# that tells more. With clang, a run that clang.list names with the same
# outcome is expected to fail.
fail() {
    if [ $compiler = clang ] && grep -q -F -x "$1 at $2 ($3)" $TORTURE/clang.list; then
        echo "expected: $1 at $2 ($3)"
    elif [ -n "$4" ]; then
        echo "FAILED: $1 at $2 ($3; see $4)"
    else
        echo "FAILED: $1 at $2 ($3)"
    fi
}

# compile SOURCE OBJECT LOG FLAG...: compile one source of a program. GCC
# 16 compiles C23 by default and takes the definitions of functions of K&R
# in it, which clang takes only before C23, so clang compiles a program
# that names no dialect as C17, its default, and when that fails, as C23.
compile() {
    source=$1 object=$2 log=$3
    shift 3
    if $ALM $HOSTED "$@" -I$HUNT/include -c $source -o $object > $log 2>&1; then
        return 0
    fi
    case " $* " in
    *" -std="*) return 1 ;;
    esac
    [ $compiler = clang ] &&
        $ALM $HOSTED -std=gnu23 "$@" -I$HUNT/include -c $source -o $object > $log.c23 2>&1
}

# link_program ELF LOG OBJECT...: link the objects of a program with the
# library at the level of the run
link_program() {
    elf=$1 log=$2
    shift 2
    $LLVM/ld.lld --allow-multiple-definition -T $HUNT/hunt.ld -o $elf \
        $LIB/start.o "$@" $LIB/lib.o $LIB/libc$level.o $LIB/console.o $RT > $log 2>&1
}

# lineof IP: FILE:LINE of the instruction at IP of $g/p.elf, the file named
# from the directory of the programs; nothing for code with no debug
# information or for line 0
lineof() {
    $LLVM/llvm-objdump -d -l --no-show-raw-insn --start-address=0x$1 \
        --stop-address=$(printf '0x%x' $((0x$1 + 1))) $g/p.elf |
        sed -n -e 's|^; \(/.*:[1-9][0-9]*\)$|\1|p' |
        sed -e "s|^$top/||" -e "s|^$EXECUTE/||" -e "s|^$TORTURE/||"
}

# longjmp CHECK: the last longjmp of the run in $p before its last
# instruction at CHECK, or before `abort` when CHECK is empty, as two
# addresses: that of the jump and that of the instruction it came to. A
# longjmp is a `jmp` through a register to an instruction of another
# function that is not its first, as `__builtin_longjmp` makes; a call, a
# return and a jump to the first instruction of a function are none. The
# disassembly $g/dis gives the function of each instruction.
longjmp() {
    awk -v main="$main" -v entry="$entry" -v check="$1" '
        FNR == NR && $1 ~ /^[0-9a-f]+$/ && $2 ~ /^<.*>:$/ {
            name = $2
            start = $1
        }
        FNR == NR && $1 ~ /^[0-9a-f]+:$/ {
            ip = substr($1, 1, length($1) - 1)
            fn[ip] = name
            first[ip] = (ip == start)
            through[ip] = ($2 == "jmp" && $3 !~ /^0x/)
        }
        FNR == NR { next }
        $2 == main { jump = found = "" }
        $2 == entry { print (check == "" ? jump : found); exit }
        through[prev] && fn[$2] != fn[prev] && !first[$2] { jump = prev " " $2 }
        $2 == check { found = jump }
        { prev = $2 }' $g/dis $p/last
}

# site FLAG...: where the run in $p, which ended in `abort`, came to it,
# the file named from the directory of the programs: `after FILE:LINE`,
# the line of the last conditional jump before the first instruction of
# `abort`, which is the check that took the way to it; or, when no check
# ran since `main` began, `at FILE:LINE`, the last line before `abort`.
# The call of `abort` does not name the check, since a compiler may make
# one call serve several: clang gives that call line 0, and GCC the line of
# one of the checks.
#
# When a longjmp came before the check, or before `abort` when there is
# none, `, after a longjmp from FILE:LINE to FILE:LINE` follows, with the
# line of the jump and that of the instruction it came to, which is the
# one after the `__builtin_setjmp` that saved its address. So an `abort`
# that the check of the value of a setjmp takes on its second return is
# told from one on its first, which runs the same jump.
#
# The sources are built again with -g into $p/g, whose image must be the
# same as the run's. The file `last` of the run gives the instructions
# before `abort`, searched back to the first of `main` at most, and
# llvm-objdump the line of each.
site() {
    g=$p/g
    mkdir $g
    objects=
    n=0
    for source in $sources; do
        n=$((n + 1))
        if ! compile $source $g/$n.o $g/cc$n.log $level -g "$@"; then
            echo "at an unknown site: the compiler fails with -g"
            return
        fi
        objects="$objects $g/$n.o"
    done
    if ! link_program $g/p.elf $g/ld.log $objects ||
       ! $ELF2FW $g/p.elf $g/p.bin > $g/elf2fw.log 2>&1; then
        echo "at an unknown site: the link fails with -g"
        return
    fi
    if ! cmp -s $p/p.bin $g/p.bin; then
        echo "at an unknown site: -g changes the image"
        return
    fi
    if ! $LLVM/llvm-objdump -d --no-show-raw-insn $g/p.elf > $g/dis; then
        echo "at an unknown site: llvm-objdump fails"
        return
    fi
    $LLVM/llvm-nm $g/p.elf > $g/nm
    main=$(awk '$2 == "T" && $3 == "main" { print $1 }' $g/nm)
    entry=$(awk '$2 == "T" && $3 == "abort" { print $1 }' $g/nm)
    ips=$(awk -v main="$main" -v entry="$entry" '
        $2 == main { n = 0 }
        $2 == entry { for (i = n; i > 0; i--) print ip[i]; exit }
        { ip[++n] = $2 }' $p/last)
    check= at=
    for ip in $ips; do
        line=$(lineof $ip)
        case $(awk -v ip=$ip: '$1 == ip { print $2 }' $g/dis) in
        jmp)
            ;;
        j*)
            check=$ip
            break
            ;;
        esac
        at=${at:-$line}
    done
    if [ -n "$check" ]; then
        where="after ${line:-an unknown check: the jump at 0x$check has no line}"
    else
        where="at ${at:-an unknown site: no line before it}"
    fi
    jump=$(longjmp $check)
    if [ -n "$jump" ]; then
        from=$(lineof ${jump% *}) to=$(lineof ${jump#* })
        where="$where, after a longjmp from ${from:-0x${jump% *}} to ${to:-0x${jump#* }}"
    fi
    echo "$where"
}

# one NAME LEVEL run FACTOR SOURCE... -- FLAG..., or NAME LEVEL skip REASON:
# build and run one program at the level, or name why it is skipped
one() {
    name=$1 level=$2 kind=$3
    shift 3
    if [ $kind = skip ]; then
        echo "skip: $name at $level ($*)"
        return
    fi
    bound=$(($1 * BOUND))
    shift
    sources=
    while [ "$1" != -- ]; do
        sources="$sources $1"
        shift
    done
    shift
    p=$OUT/$(echo $name | tr / _)$level
    mkdir -p $p
    objects=
    n=0
    for source in $sources; do
        n=$((n + 1))
        if ! compile $source $p/$n.o $p/cc$n.log $level "$@"; then
            reason=$(extension $p/cc$n.log)
            if [ -n "$reason" ]; then
                echo "skip: $name at $level (a GNU extension clang lacks: $reason)"
                remove $p
                return
            fi
            reason=$(hosted $p/cc$n.log)
            if [ -n "$reason" ]; then
                echo "skip: $name at $level ($reason)"
                remove $p
            else
                fail $name $level "the compiler" $p/cc$n.log
            fi
            return
        fi
        objects="$objects $p/$n.o"
    done
    if ! link_program $p/p.elf $p/ld.log $objects; then
        reason=$(hosted $p/ld.log)
        builtins=$(builtins $p/ld.log)
        if [ $compiler = clang ] && [ -n "$builtins" ]; then
            echo "skip: $name at $level (a GNU extension clang lacks:" $builtins")"
            remove $p
        elif [ -n "$reason" ]; then
            echo "skip: $name at $level ($reason)"
            remove $p
        else
            missing=$(undefined $p/ld.log)
            fail $name $level "the link${missing:+: undefined $missing}" $p/ld.log
        fi
        return
    fi
    if ! $ELF2FW $p/p.elf $p/p.bin > $p/elf2fw.log 2>&1; then
        fail $name $level asc_elf2fw $p/elf2fw.log
        return
    fi
    $REFTRACE -q -r -n $bound -l $p/last -o $p/out $p/p.bin 2> $p/log
    status=$?
    code=$(sed -n -e 's/.*with the failure code \([0-9]*\) .*/\1/p' $p/log)
    if [ $status -eq 0 ]; then
        echo "passed: $name at $level"
        remove $p
    elif [ $status -eq 1 ] && [ "$code" = 57005 ]; then
        fail $name $level "abort $(site "$@")"
    elif [ $status -eq 1 ] && [ "$code" -ge 65536 ] && [ "$code" -lt 131072 ]; then
        fail $name $level "exit $((code - 65536))"
    elif [ $status -eq 4 ]; then
        fail $name $level "no end within $bound instructions"
    else
        fail $name $level "status $status on the emulator" $p/log
    fi
}

# Run by xargs: `one CC OUT NAME LEVEL ...`, with CC and OUT already taken.
if [ $xargs_run -eq 1 ]; then
    one "$@"
    exit 0
fi

# Preparation

if [ $compiler = gcc ] && [ ! -x $ALM ]; then
    echo "FAILED: torture/gcc: $ALM is not built; run make first"
    exit 1
fi
if [ ! -f "$RT" ]; then
    echo "FAILED: torture/$compiler: the runtime library ${RT:-libgcc.a} is not built"
    exit 1
fi
for tool in $LLVM/clang $LLVM/ld.lld; do
    if [ ! -f $tool ]; then
        echo "FAILED: torture/$compiler: $tool is not built; run make in ../asc2-llvm first"
        exit 1
    fi
done

for dir in ../asc2-tools/elf2fw ../asc2-tools/reftrace; do
    if ! make -s -C $dir > /dev/null; then
        echo "FAILED: make in $dir"
        exit 1
    fi
done

# The programs come from the archive of GCC that the Makefile checks.
if [ ! -d $EXECUTE ] && ! make -s build/gcc-16.2.0/.patched > /dev/null; then
    echo "FAILED: make build/gcc-16.2.0/.patched"
    exit 1
fi

mkdir -p build/tmp/torture
OUT=$(mktemp -d build/tmp/torture/$compiler.XXXXXX) || exit 1
LIB=$OUT/lib
mkdir $LIB
trap 'remove $OUT; exit 1' HUP INT TERM

# The library, built by the compiler under test: libc.c of the hunt at
# each level, freestanding, as the hunt builds it.
if ! $ALM -c $TORTURE/start.s -o $LIB/start.o ||
   ! $ALM -O2 -w -c $TORTURE/lib.c -o $LIB/lib.o ||
   ! $ALM -O0 -ffreestanding -w -I$HUNT/include -c $HUNT/libc.c -o $LIB/libc-O0.o ||
   ! $ALM -O2 -ffreestanding -w -I$HUNT/include -c $HUNT/libc.c -o $LIB/libc-O2.o ||
   ! $ALM -c ../asc2-tests/c/console.s -o $LIB/console.o; then
    echo "FAILED: torture/$compiler: the build of the library"
    remove $OUT
    exit 1
fi

# plan DIR LOG: run the programs of DIR as dg.py plans them, a line each
# into LOG; the status is that of xargs, which is not 0 when a run was
# killed or failed, and then xargs may have started no more
plan() {
    if ! python3 $TORTURE/dg.py $compiler $1 > $OUT/plan; then
        echo "FAILED: torture/$compiler: dg.py"
        remove $OUT
        exit 1
    fi
    xargs -P $JOBS -L 1 sh $TORTURE/run.sh one $compiler $OUT < $OUT/plan > $2
}

# The planted programs: each must end as `expect` says.
plan $TORTURE/planted $OUT/planted.log
status=$?
expect() {
    if ! grep -q -F -x "$1" $OUT/planted.log; then
        echo "FAILED: torture/$compiler: no line '$1' for planted/ (see $OUT/planted.log)"
        status=1
    fi
}
for level in -O0 -O2; do
    expect "FAILED: fails-to-compile at $level (the compiler; see $OUT/fails-to-compile$level/cc1.log)"
    expect "FAILED: fails-to-link at $level (the link: undefined link_error, link_error.1; see $OUT/fails-to-link$level/ld.log)"
    expect "FAILED: misses-a-builtin at $level (the link: undefined __builtin_planted, link_error; see $OUT/misses-a-builtin$level/ld.log)"
    expect "FAILED: aborts at $level (abort after planted/aborts.c:15)"
    expect "FAILED: second-return at $level (abort after planted/second-return.c:25, after a longjmp from planted/second-return.c:17 to planted/second-return.c:22)"
    expect "FAILED: first-return at $level (abort after planted/first-return.c:27, after a longjmp from planted/first-return.c:18 to planted/first-return.c:23)"
    expect "FAILED: returns-1 at $level (exit 1)"
    expect "passed: exits-0 at $level"
done
if [ $status -ne 0 ]; then
    echo "The logs and the files of the runs that did not pass are in $OUT"
    exit 1
fi
for run in fails-to-compile fails-to-link misses-a-builtin aborts second-return \
        first-return returns-1; do
    remove $OUT/$run-O0
    remove $OUT/$run-O2
done

# The programs of fixed/: each must pass at both levels.
failed=0
plan $TORTURE/fixed $OUT/fixed.log
status=$?
if grep -v '^passed: ' $OUT/fixed.log || [ $status -ne 0 ]; then
    echo "FAILED: torture/$compiler: fixed/ (see $OUT/fixed.log)"
    failed=1
fi
echo "torture/$compiler fixed/: $(grep -c '^passed: ' $OUT/fixed.log) passed of $(wc -l < $OUT/plan) runs"

# The torture tests

log=$OUT/log
plan $EXECUTE $log
status=$?

grep -v '^passed: ' $log | sort
for level in -O0 -O2; do
    programs=$(awk -v level=$level '$2 == level' $OUT/plan | wc -l)
    passes=$(grep -c "^passed: [^ ]* at $level\$" $log)
    failures=$(grep -c "^FAILED: [^ ]* at $level " $log)
    expected=$(grep -c "^expected: [^ ]* at $level " $log)
    skips=$(grep -c "^skip: [^ ]* at $level " $log)
    if [ $compiler = clang ]; then
        echo "torture/clang at $level: $passes passed, $failures FAILED, $expected failed as expected, $skips skipped, of $programs programs"
    else
        echo "torture/gcc at $level: $passes passed, $failures FAILED, $skips skipped, of $programs programs"
    fi
    outcomes=$((passes + failures + expected + skips))
    if [ $outcomes -ne $programs ]; then
        echo "FAILED: torture/$compiler at $level: $outcomes outcomes for $programs programs"
        failed=1
    fi
    if [ $failures -ne 0 ]; then
        failed=1
    fi
done
for reason in "a hosted C library" "the math library" \
        "a target requirement the platform lacks" "a GNU extension clang lacks"; do
    echo "runs skipped for $reason: $(grep -c "^skip: [^ ]* at -O[02] ($reason" $log)"
done
if grep '^skip: ' $log | grep -v -e "(a hosted C library" -e "(the math library" \
        -e "(a target requirement the platform lacks" -e "(a GNU extension clang lacks"; then
    echo "FAILED: torture/$compiler: a skip for a reason of no named list"
    failed=1
fi
# Each run of clang.list must end as the list says; one that passes or
# fails otherwise makes the list wrong.
if [ $compiler = clang ]; then
    while read -r run; do
        case $run in
        "#"* | "") continue ;;
        esac
        if ! grep -q -F -x "expected: $run" $log; then
            echo "FAILED: torture/clang: clang.list expects $run"
            failed=1
        fi
    done < $TORTURE/clang.list
fi
if [ $status -ne 0 ]; then
    echo "FAILED: torture/$compiler: xargs ended with status $status"
    failed=1
fi

if [ $failed -eq 0 ]; then
    remove $OUT
else
    echo "The logs and the files of the runs that did not pass are in $OUT"
fi
exit $failed
