#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds the operating systems with alm-elf-gcc and runs them on the
# emulator: xv6, whose kernel and programs alm-elf-gcc compiles and `ld.lld`
# links with the layouts of `../asc2-llvm/test/link`, and Linux without the
# MMU and with it, built by Kbuild with `CROSS_COMPILE=alm-elf-`, `ld.lld`
# and the binary tools of LLVM.
#
# xv6 is built anew in `../asc2-xv6/build/gcc`, runs its probe and runs
# `xv6-suite` with usertests. The suites `linux` and `linux-mmu` of
# `../asc2-tests` are copied into `build/os`, with their paths made
# absolute and the kernel's tools those that `make ktools TOOLCHAIN=gcc` of
# `../asc2-linux` prints, so that the kernels are built in
# `build/os/linux/build/kernel` and `build/os/linux-mmu/build/kernel` and
# type the suites' own sessions.
#
# The compiler must be the GCC whose version the Makefile of this
# directory pins. For each image the script prints one compile command of
# its kernel, as its build ran it, which must run this GCC; the `.comment`
# of objects that this GCC must have compiled, which must name it and
# nothing else; the `.comment` of the ELF, which must name it and `ld.lld`;
# and the SHA-256 of the image and of the ELF.
#
#     sh test/os/run.sh
#
# The script needs `make` in this directory and in `../asc2-llvm`. A
# build of the kernel takes 6 jobs; JOBS=N gives it N.

cd "$(dirname "$0")/../.." || exit 1

ROOT=$(cd .. && pwd)
OS=$(pwd)/build/os
GCC=$(pwd)/build/install/bin/alm-elf-gcc
READELF=$ROOT/asc2-llvm/build/bin/llvm-readelf
OBJCOPY=$ROOT/asc2-llvm/build/bin/llvm-objcopy
JOBS=${JOBS:-6}
VERSION=$(sed -n 's/^VERSION=//p' Makefile)
IDENT="GCC: (GNU) $VERSION"

fail()
{
    echo "FAILED: os ($1)"
    exit 1
}

# suite NAME: copies the files of `../asc2-tests/NAME` into `build/os/NAME`
# and rewrites its Makefile.
suite()
{
    mkdir -p "$OS/$1" || fail "mkdir $OS/$1"
    for f in "$ROOT/asc2-tests/$1"/*; do
        if [ -f "$f" ]; then
            cp "$f" "$OS/$1/" || fail "cp $f"
        fi
    done
    sed -e "s|\.\./\.\./|$ROOT/|g" \
        -e "s|\$(abspath \.\./c)|$ROOT/asc2-tests/c|" \
        -e "s|^KMAKE=.*|KMAKE=\$(MAKE) -C \$(SRC) ARCH=alm $KTOOLS|" \
        "$ROOT/asc2-tests/$1/Makefile" > "$OS/$1/Makefile" || fail "sed $1"
}

# comments FILE: prints the strings of `.comment` of FILE, one on a line.
comments()
{
    $READELF -p .comment "$1" | sed -n 's/^ *\[ *[0-9a-f]*\] *//p'
}

# compiled NAME OBJECT: checks that this GCC compiled OBJECT. An object
# holds in `.comment` the name of the compiler that made it; a linked ELF
# holds the names of all its objects, so one of GCC there does not show
# that GCC compiled the others.
compiled()
{
    text=$(comments "$2")
    [ "$text" = "$IDENT" ] || fail "$1: .comment of $2 is '$text', not '$IDENT'"
    echo "$1: object: ${2#$ROOT/}: $text"
}

# linked NAME ELF: prints the strings of `.comment` of ELF; one must name
# this GCC and one `ld.lld`.
linked()
{
    text=$(comments "$2")
    printf '%s\n' "$text" | sed "s|^|$1: comment: |"
    printf '%s\n' "$text" | grep -qxF "$IDENT" ||
        fail "$1: .comment of $2 names no $IDENT"
    printf '%s\n' "$text" | grep -q '^Linker: LLD ' ||
        fail "$1: .comment of $2 names no ld.lld"
}

# hashes NAME FILE...: prints the SHA-256 of each FILE, one line for each.
# sha256sum hashes one file at a time, and all that it prints must be one
# line: a digest of 64 hex digits, two blanks and the name of that file.
hashes()
{
    name=$1
    shift
    for file in "$@"; do
        sum=$(sha256sum "$file") || fail "$name: sha256sum $file"
        digest=${sum%%  *}
        case $digest in
        *[!0-9a-f]*) digest= ;;
        esac
        [ ${#digest} -eq 64 ] && [ "$sum" = "$digest  $file" ] ||
            fail "$name: sha256sum gave no digest of $file: '$sum'"
        printf '%s: sha256: %s\n' "$name" "$sum"
    done
}

# kernel NAME: checks and prints the kernel of the suite NAME. Kbuild
# saves in `init/.main.o.cmd` the command that compiled `init/main.o`,
# which ends in blanks; the command must run the compiler of KTOOLS on
# `init/main.c`.
kernel()
{
    out=$OS/$1/build/kernel
    cmd=$(sed -n 's/^savedcmd_init\/main\.o := \(.*[^ ]\) *$/\1/p' "$out/init/.main.o.cmd")
    case $cmd in
    "$KCC "*" -c -o init/main.o "*"/init/main.c")
        ;;
    *)
        fail "$1: init/.main.o.cmd saves no command of $KCC for init/main.c: '$cmd'"
        ;;
    esac
    echo "$1: compile: $cmd"
    compiled "$1" "$out/init/main.o"
    linked "$1" "$out/vmlinux"
    hashes "$1" "$out/arch/alm/boot/Image" "$out/vmlinux"
}

[ "$($GCC -dumpversion)" = "$VERSION" ] || fail "$GCC is not GCC $VERSION"

# xv6, its kernel and its programs. The build starts from an empty folder,
# so that its log holds the commands that compiled each object;
# `--no-silent` undoes the -s that MAKEFLAGS brings from a make that runs
# this script, as `make -s -C test os` does.
XV6=$ROOT/asc2-xv6
B=$XV6/build/gcc
mkdir -p "$OS" || fail "mkdir $OS"
make -s -C "$XV6" TOOLCHAIN=gcc clean || fail "make clean of xv6"
make --no-silent -C "$XV6" -j 2 TOOLCHAIN=gcc all build/gcc/probe.bin > "$OS/xv6.log" 2>&1 ||
    { tail -n 20 "$OS/xv6.log"; fail "the build of xv6"; }
cmd=$(grep -x '.* -c -o build/gcc/main\.o main\.c' "$OS/xv6.log")
[ -n "$cmd" ] && (cd "$XV6" && [ "${cmd%% *}" -ef "$GCC" ]) ||
    fail "xv6: the log of the build has no command of $GCC for main.c: '$cmd'"
echo "xv6: compile: $cmd"
compiled xv6 "$B/main.o"
compiled xv6 "$B/user/usertests.o"

# The probe, the kernel with its program in place of the disk. Its image.o
# must hold the `init` of this build.
compiled xv6/probe "$B/probe/probe.o"
linked xv6/probe/init "$B/probe/init"
$OBJCOPY -O binary -j .text "$B/probe/image.o" - |
    head -c "$(wc -c < "$B/probe/init")" | cmp -s - "$B/probe/init" ||
    fail "xv6/probe: $B/probe/image.o holds another program than $B/probe/init"
linked xv6/probe "$B/probe.elf"
hashes xv6/probe "$B/probe.bin" "$B/probe.elf"
make -s -C "$XV6" TOOLCHAIN=gcc probe || fail "xv6/probe"

linked xv6 "$B/xv6.elf"
hashes xv6 "$B/xv6.bin" "$B/fs.img" "$B/xv6.elf"
make -s -C "$ROOT/asc2-tests" xv6-suite TOOLCHAIN=gcc \
    XV6="$B/xv6.bin" XV6_DISK="$B/fs.img" || fail "xv6"

KTOOLS=$(make -s -C "$ROOT/asc2-linux" ktools TOOLCHAIN=gcc) ||
    fail "make ktools"
KCC=$(printf '%s\n' $KTOOLS | sed -n 's/^CROSS_COMPILE=//p')gcc
[ "$KCC" -ef "$GCC" ] || fail "make ktools names $KCC, not $GCC"

# Linux without the MMU
suite linux
make -C "$OS/linux" -j "$JOBS" kernel > "$OS/linux/build.log" 2>&1 ||
    { tail -n 20 "$OS/linux/build.log"; fail "the kernel of linux"; }
kernel linux
make -s -C "$OS/linux" boot session || fail "linux"

# Linux with the MMU
suite linux-mmu
make -C "$OS/linux-mmu" -j "$JOBS" kernel > "$OS/linux-mmu/build.log" 2>&1 ||
    { tail -n 20 "$OS/linux-mmu/build.log"; fail "the kernel of linux-mmu"; }
kernel linux-mmu
make -s -C "$OS/linux-mmu" all || fail "linux-mmu"

echo "passed: os (GCC $VERSION)"
