#!/bin/sh
#
# hunt.sh: the hunt for wrong code. Each program is built for Alm by clang
# at -O0 and at -O2 and run on the emulator, and what it prints must equal
# what the same program prints when gcc builds it for the host.
#
# Usage: test/hunt/hunt.sh [cases | csmith FIRST LAST | single], in
#        asc2-llvm after `make`; with no argument it runs the cases, csmith's
#        seeds 1 to 1000 and then the programs of single.list. JOBS (2)
#        programs run at once.
#
# The toolchain for Alm and the scratch folder are parameters, so that
# asc2-gcc/test/csmith/ runs the same hunt with GCC:
#
#   HUNT_CC   the compiler and its flags for the target (clang of this
#             directory, `build/bin/clang --target=alm`); its first word
#             is the compiler, whose path therefore can hold no space;
#   HUNT_RT   the runtime library (the runtime of that clang);
#   HUNT_OUT  the scratch folder (build/hunt), which holds csmith's build
#             and the unpacked SingleSource too.
#
# A path in them is absolute or relative to this directory. The flags of
# the hunt below are added to HUNT_CC, and LLVM's ld.lld and llvm-objcopy
# link the program whatever its compiler.
#
# 0. cases/ holds the programs reduced from what the hunt has found, each
#    with a comment on the bug it found.
# 1. csmith 2.3.0 writes a random program for each seed, with no floating
#    point, no `argc` and no packed struct (`--no-argc --no-float
#    --no-packed-struct`), that prints the checksum of its globals. Alm
#    traps a misaligned access, and csmith takes the address of a packed
#    member, which x86 allows and C does not. The script builds csmith in
#    build/hunt from the archive in DIST, which it downloads from the
#    project's release when missing.
# 2. single.list names the programs of SingleSource of the LLVM test-suite
#    23.1.6 and the flags each needs; its header says how they were chosen.
#    The script unpacks SingleSource in build/hunt.
#
# A program runs on top of the small C library of this directory, the same
# source on both machines: libc.c has printf and the rest that the programs
# call, over the `put_char` and `halt` of each machine (host.c for i386 and
# Linux, the console of asc2-tests and halt.s for Alm). The object of the
# program has its `main` renamed `test_main`, and harness.c calls it and
# passes its result to `exit`, which prints it, so the output ends with the
# status. A definition of the program wins over one of the library of the
# same name (`--allow-multiple-definition`).
#
# The host is i386 with `int`, `long` and pointers of 32 bits, signed
# `char`, and `long long` and `double` aligned to 8 bytes in a struct, as
# Alm (`gcc -m32 -fsigned-char -malign-double`); the reference is built at
# -O2. A program that writes a union through one member and reads another
# prints what the layout gives, so the layouts must agree. csmith takes
# pointers of different types to the members of a union, which C's rule of
# aliasing does not allow, so the reference is built with
# `-fno-strict-aliasing`, and gcc does not reorder those accesses; seed
# 24943 printed another checksum without it.
# On Alm the program is linked with the runtime library, that of clang
# unless HUNT_RT names another, as codegen.sh does, and laid out by hunt.ld:
# start.s alone in the boot ROM and the rest in RAM, run by the emulator
# with 8 MB of RAM, so that a program of more than the 256 KB of the boot
# ROM runs, and the stack and the heap of libc.c have room. Old C, with its
# implicit `int`, implicit declarations and `return` with no value in an
# `int` function, is accepted by both compilers. The library is built
# freestanding, so that no compiler makes its loops calls to itself; the
# program is built hosted (`-fhosted`), so that a `main` that ends without
# `return` returns 0, as C99 says.
#
# A program whose host build fails, or that does not end on the host within
# 10 s or is killed there, is skipped; one that the compiler or ld.lld
# cannot build for Alm is a build failure; one that has not ended within
# BOUND instructions on the emulator is named too. Each of those is printed
# and counted, and each seed of csmith must be skipped or have a line at
# each level. Of csmith and single, a different output, a crash on the
# emulator or a build failure fails, and so does a level where fewer than
# half of the seeds or programs are compared; a reduced case of cases/ must pass at both levels, so
# one skipped, not built or without an end fails too. A run that xargs
# reports killed or failed fails as well, since its program may be in no
# count. The files of a program are in cases, csmith/SEED or single of the
# scratch folder and are removed when it passes at both levels.

LLVM=build/bin
HUNT=test/hunt

if [ $# -ne 0 ]; then
    case $1 in
        cases | csmith | single | one) ;;
        *)
            echo "hunt.sh: no suite '$1'; the suites are cases, csmith FIRST LAST and single" >&2
            exit 2
            ;;
    esac
fi
# seq reads 010 as ten and the shell's arithmetic as eight, so the count of seeds that the verdict of csmith
# takes would not be the seeds run: its bounds are decimal numbers without leading zeros
if [ "${1:-}" = csmith ]; then
    for bound in "${2:-1}" "${3:-1000}"; do
        case $bound in
            '' | 0?* | *[!0-9]*)
                echo "hunt.sh: the seed bound '$bound' is not a decimal number without leading zeros" >&2
                exit 2
                ;;
        esac
    done
fi
CSUITE=../asc2-tests
C=$CSUITE/build/c
RT=${HUNT_RT:-build/lib/clang/23/lib/alm/libclang_rt.builtins.a}
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw_8m
REFTRACE=../asc2-tools/reftrace/asc_reftrace_8m
OUT=${HUNT_OUT:-build/hunt}
LIB=$OUT/lib
JOBS=${JOBS:-2}
BOUND=2000000000
DIST=${DIST:-build/dist}

CSMITH_TARBALL=csmith-2.3.0.tar.gz
CSMITH_URL=https://github.com/csmith-project/csmith/archive/refs/tags/$CSMITH_TARBALL
CSMITH_SHA256=9d024a6b202f6a1b9e01351218a85888c06b67b837fe4c6f8ef5bd522fae098c
CSMITH=$OUT/csmith-csmith-2.3.0
SUITE_TARBALL=test-suite-23.1.6.src.tar.xz
SUITE_URL=https://github.com/llvm/llvm-project/releases/download/llvmorg-23.1.6/$SUITE_TARBALL
SUITE_SHA256=f001319409b96e259dd553f9c8954a4a569411820339c9e4cf5e7102e4da987e
SINGLE=$OUT/test-suite-23.1.6.src/SingleSource

cd "$(dirname "$0")/../.." || exit 1
top=$(pwd)

# csmith runs in the directory of its program, so its path is absolute
case $CSMITH in
/*) csmith=$CSMITH/b/src/csmith ;;
*) csmith=$top/$CSMITH/b/src/csmith ;;
esac

ALMCC=${HUNT_CC:-$LLVM/clang --target=alm}
ALMCC_NAME=$(basename "${ALMCC%% *}")
ALM="$ALMCC -ffreestanding -std=gnu17 -I$HUNT/include -w
     -Wno-error=implicit-int -Wno-error=implicit-function-declaration
     -Wno-error=int-conversion -Wno-error=incompatible-pointer-types
     -Wno-error=return-mismatch"
HOST="gcc -m32 -fsigned-char -malign-double -fno-strict-aliasing
      -ffreestanding -fno-stack-protector -fno-pie -nostdinc
      -isystem $(gcc -print-file-name=include) -std=gnu17 -fpermissive -I$HUNT/include -w"

# remove PATH: remove the files at PATH, absolute or relative to this
# directory, by their absolute path
remove() {
    case $1 in
    /*) rm -rf "$1" ;;
    *) rm -rf "$top/$1" ;;
    esac
}

# One program

# alm NAME DIR SRC LEVEL FLAGS: build the program for Alm at the level, run
# it and compare its output with the host's; print the result
alm() {
    name=$1 dir=$2 src=$3 level=$4
    shift 4
    p="$dir/alm$level"
    if ! $ALM -fhosted "$level" "$@" -c "$src" -o "$p.o" 2> "$p.cc.log"; then
        echo "build: $name at $level ($ALMCC_NAME; see $p.cc.log)"
        return 1
    fi
    if ! $LLVM/llvm-objcopy --redefine-sym main=test_main "$p.o" ||
       ! $LLVM/ld.lld --allow-multiple-definition -T "$HUNT/hunt.ld" -o "$p.elf" \
            "$LIB/start.o" "$p.o" "$LIB/harness.alm.o" "$LIB/libc$level.alm.o" "$LIB/halt.o" \
            "$C/console.o" "$RT" 2> "$p.ld.log" ||
       ! $ELF2FW "$p.elf" "$p.bin" > /dev/null 2>> "$p.ld.log"; then
        echo "build: $name at $level (ld.lld; see $p.ld.log)"
        return 1
    fi
    $REFTRACE -q -r -n $BOUND -o "$p.out" "$p.bin" 2> "$p.log"
    status=$?
    if [ $status -eq 4 ]; then
        echo "bound: $name at $level (no end within $BOUND instructions)"
        return 1
    elif [ $status -ne 0 ]; then
        echo "FAILED: $name at $level (status $status on the emulator; see $p.log)"
        return 1
    elif ! cmp -s "$dir/host.out" "$p.out"; then
        echo "FAILED: $name at $level (the output differs; compare $dir/host.out and $p.out)"
        return 1
    fi
    echo "passed: $name at $level"
}

# one NAME DIR SRC FLAGS: build the program for the host and run it there,
# then build and run it for Alm at both levels
one() {
    name=$1 dir=$2 src=$3
    shift 3
    if ! $HOST -fhosted -O2 "$@" -c "$src" -o "$dir/host.o" 2> "$dir/host.cc.log" ||
       ! $LLVM/llvm-objcopy --redefine-sym main=test_main "$dir/host.o" ||
       ! gcc -m32 -nostdlib -static -no-pie -Wl,--allow-multiple-definition -o "$dir/host" \
            "$dir/host.o" "$LIB/harness.o" "$LIB/libc.o" "$LIB/host.o" 2> "$dir/host.ld.log"; then
        echo "skip: $name (the host build)"
        return
    fi
    timeout 10 "$dir/host" > "$dir/host.out" 2>&1
    status=$?
    if [ $status -eq 124 ]; then
        echo "skip: $name (no end on the host within 10 s)"
        return
    elif [ $status -ge 128 ]; then
        echo "skip: $name (status $status on the host)"
        return
    fi
    passed=1
    alm "$name" "$dir" "$src" -O0 "$@" || passed=0
    alm "$name" "$dir" "$src" -O2 "$@" || passed=0
    if [ $passed -eq 1 ]; then
        remove "$dir"
    fi
}

# Run by xargs: `one case NAME`, `one csmith SEED` or `one single PATH FLAGS`.
if [ "$1" = one ]; then
    kind=$2 arg=$3
    shift 3
    if [ "$kind" = case ]; then
        dir=$OUT/cases/$arg
        mkdir -p "$dir"
        one "cases/$arg" "$dir" "$HUNT/cases/$arg.c"
    elif [ "$kind" = csmith ]; then
        dir=$OUT/csmith/$arg
        mkdir -p "$dir"
        # csmith writes platform.info in the directory where it runs
        if ! (cd "$dir" && "$csmith" --seed "$arg" --no-argc --no-float \
                --no-packed-struct -o p.c) > /dev/null 2>&1; then
            echo "skip: csmith/$arg (csmith)"
            exit 0
        fi
        one "csmith/$arg" "$dir" "$dir/p.c" "-I$CSMITH/runtime" "-I$CSMITH/b/runtime"
    else
        dir=$OUT/single/$(echo "$arg" | sed -e 's|/|_|g' -e 's|\.c$||')
        mkdir -p "$dir"
        one "$arg" "$dir" "$SINGLE/$arg" "$@"
    fi
    exit 0
fi

# Preparation

if [ -n "${HUNT_CC:-}" ] && [ ! -f "${ALMCC%% *}" ]; then
    echo "FAILED: HUNT_CC begins with '${ALMCC%% *}', which is not a file: its first word is the compiler, whose path can hold no space"
    exit 1
fi
for tool in "${ALMCC%% *}" "$LLVM/clang" "$LLVM/ld.lld" "$LLVM/llvm-objcopy" "$RT"; do
    if [ ! -f "$tool" ]; then
        echo "FAILED: $tool is not built; run make first"
        exit 1
    fi
done

for dir in ../asc2-tools/elf2fw ../asc2-tools/reftrace; do
    if ! make -s -C $dir > /dev/null; then
        echo "FAILED: make in $dir"
        exit 1
    fi
done

mkdir -p "$LIB"
if ! make -s -C $CSUITE c-suite > "$LIB"/c-suite.log 2>&1; then
    cat "$LIB"/c-suite.log
    echo "FAILED: make c-suite in $CSUITE"
    exit 1
fi

# fetch TARBALL URL SHA256: download the archive into DIST unless it is
# there, and check it
fetch() {
    if [ ! -f "$DIST"/"$1" ]; then
        mkdir -p "$DIST"
        curl -f -L -o "$DIST"/"$1".part "$2" && mv "$DIST"/"$1".part "$DIST"/"$1"
    fi
    if ! (shasum -a 256 "$DIST"/"$1" 2> /dev/null || sha256sum "$DIST"/"$1") | grep -q "^$3 "; then
        echo "FAILED: $DIST/$1 is missing or its SHA-256 differs"
        exit 1
    fi
}

if [ ! -x "$CSMITH"/b/src/csmith ]; then
    fetch $CSMITH_TARBALL $CSMITH_URL $CSMITH_SHA256
    tar -xzmf "$DIST"/$CSMITH_TARBALL -C "$OUT"
    if ! (cmake -S "$CSMITH" -B "$CSMITH"/b -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_POLICY_VERSION_MINIMUM=3.5 && cmake --build "$CSMITH"/b -j 2) \
            > "$OUT"/csmith.log 2>&1; then
        tail -20 "$OUT"/csmith.log
        echo "FAILED: the build of csmith (see $OUT/csmith.log)"
        exit 1
    fi
fi

if [ ! -d "$SINGLE" ]; then
    fetch $SUITE_TARBALL $SUITE_URL $SUITE_SHA256
    tar -xJmf "$DIST"/$SUITE_TARBALL -C "$OUT" test-suite-23.1.6.src/SingleSource
fi

# The library: libc.c at each level for Alm and at -O2 for the host. GCC
# would make the loops of host.c calls to the memset and memcpy they define.
if ! $HOST -O2 -c $HUNT/libc.c -o "$LIB"/libc.o ||
   ! $HOST -O2 -fno-tree-loop-distribute-patterns -c $HUNT/host.c -o "$LIB"/host.o ||
   ! $HOST -O2 -c $HUNT/harness.c -o "$LIB"/harness.o ||
   ! $ALM -O0 -c $HUNT/libc.c -o "$LIB"/libc-O0.alm.o ||
   ! $ALM -O2 -c $HUNT/libc.c -o "$LIB"/libc-O2.alm.o ||
   ! $ALM -O2 -c $HUNT/harness.c -o "$LIB"/harness.alm.o ||
   ! $LLVM/clang --target=alm -c $HUNT/halt.s -o "$LIB"/halt.o ||
   ! $LLVM/clang --target=alm -c $HUNT/start.s -o "$LIB"/start.o; then
    echo "FAILED: the build of the library"
    exit 1
fi

# The hunt

failed=0

# report KIND STATUS: count the lines of the log of the kind and print all
# but the passes; STATUS is that of xargs, which is not 0 when a run was
# killed or failed, and then xargs may have started no more
report() {
    log=$OUT/$1.log
    grep -v '^passed: ' "$log"
    printf '%s: %d passed, %d FAILED, %d build failures, %d without an end, %d skipped\n' "$1" \
        $(grep -c '^passed: ' "$log") $(grep -c '^FAILED: ' "$log") $(grep -c '^build: ' "$log") \
        $(grep -c '^bound: ' "$log") $(grep -c '^skip: ' "$log")
    if grep -q '^FAILED: ' "$log"; then
        failed=1
    fi
    # all skipped, or none built: nothing was compared, which is no pass
    if ! grep -q '^passed: ' "$log"; then
        echo "FAILED: $1: no program was compared"
        failed=1
    fi
    if [ "$2" -ne 0 ]; then
        echo "FAILED: $1: xargs ended with status $2"
        failed=1
    fi
}

if [ $# -eq 0 ] || [ "$1" = cases ]; then
    remove "$OUT/cases"
    ls $HUNT/cases | sed -n -e 's/\.c$//p' | xargs -P "$JOBS" -n 1 sh "$HUNT"/hunt.sh one case > "$OUT"/cases.log
    report cases $?
    passes=$(grep -c '^passed: ' "$OUT"/cases.log)
    cases=$(ls $HUNT/cases | grep -c '\.c$')
    if [ "$passes" -ne $((2 * cases)) ]; then
        echo "FAILED: cases: $passes passes of $((2 * cases)); each case must pass at -O0 and at -O2"
        failed=1
    fi
fi

if [ $# -eq 0 ] || [ "$1" = csmith ]; then
    remove "$OUT/csmith"
    seq "${2:-1}" "${3:-1000}" | xargs -P "$JOBS" -n 1 sh "$HUNT"/hunt.sh one csmith > "$OUT"/csmith.log
    report csmith $?
    # each seed is skipped, or has a line at each level
    seeds=$((${3:-1000} - ${2:-1} + 1))
    skips=$(grep -c '^skip: ' "$OUT"/csmith.log)
    runs=$(grep -c -e '^passed: ' -e '^FAILED: ' -e '^build: ' -e '^bound: ' "$OUT"/csmith.log)
    if [ "$runs" -ne $((2 * (seeds - skips))) ]; then
        echo "FAILED: csmith: $runs runs and $skips skips for $seeds seeds"
        failed=1
    fi
    # a few compared and the rest not built or without an end is no pass
    builds=$(grep -c '^build: ' "$OUT"/csmith.log)
    if [ "$builds" -ne 0 ]; then
        echo "FAILED: csmith: $builds build failures"
        failed=1
    fi
    for level in -O0 -O2; do
        compared=$(grep -c "^passed: csmith/[0-9]* at $level\$" "$OUT"/csmith.log)
        if [ $((2 * compared)) -lt "$seeds" ]; then
            echo "FAILED: csmith at $level: $compared compared of $seeds seeds, fewer than half"
            failed=1
        fi
    done
fi

if [ $# -eq 0 ] || [ "$1" = single ]; then
    remove "$OUT/single"
    grep '^skip ' $HUNT/single.list | sed -e 's/^skip \([^ ]*\) \(.*\)/skip: \1 (\2)/' > "$OUT"/single.log
    grep -v '^#' $HUNT/single.list | grep -v '^skip ' | grep -v '^$' |
        xargs -P "$JOBS" -L 1 sh "$HUNT"/hunt.sh one single >> "$OUT"/single.log
    report single $?
    # as for csmith: a program that does not build fails, and so does a level
    # where fewer than half of the programs of the list were compared
    builds=$(grep -c '^build: ' "$OUT"/single.log)
    if [ "$builds" -ne 0 ]; then
        echo "FAILED: single: $builds build failures"
        failed=1
    fi
    programs=$(grep -v '^#' "$HUNT"/single.list | grep -v '^skip ' | grep -c -v '^$')
    for level in -O0 -O2; do
        compared=$(grep -c "^passed: .* at $level\$" "$OUT"/single.log)
        if [ $((2 * compared)) -lt "$programs" ]; then
            echo "FAILED: single at $level: $compared compared of $programs programs, fewer than half"
            failed=1
        fi
    done
fi

exit $failed
