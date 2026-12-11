#!/bin/sh
# Build BusyBox for Windows, the shell and the few commands that the make
# of a Windows package runs, for x86-64 and for Arm into OUT:
#
#   busybox.sh OUT
#
# The author publishes the programs on frippery.org, which refuses GitHub's
# runners, so the workflow builds them as the author does, across from an
# Ubuntu system: with MinGW's GCC of the distribution for x86-64 and with
# the clang of llvm-mingw for Arm. The source is the release in the
# author's repository; it goes into OUT with the two programs.
set -eu
out=$(mkdir -p "$1" && cd "$1" && pwd)
revision=FRP-6354-g5f09fb446
source_sha256=b076d55e4aca74d57d4e77c2ca77abc94dd4926f424fa752889414e1b68f6ebc
llvm=llvm-mingw-20250528-msvcrt-ubuntu-22.04-x86_64
llvm_sha256=75668463f1b137fefd9ebdbd4fd5a57c1bde4475e817290bb6387dfefe9d38f3
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# fetch URL FILE SHA256
fetch()
{
    curl -f -L --retry 3 -o "$2" "$1"
    echo "$3  $2" | sha256sum -c -
}

fetch "https://github.com/rmyorston/busybox-w32/archive/refs/tags/$revision.tar.gz" \
    "$out/busybox-w32-$revision.tar.gz" $source_sha256
fetch "https://github.com/mstorsjo/llvm-mingw/releases/download/20250528/$llvm.tar.xz" \
    "$work/llvm.tar.xz" $llvm_sha256
tar -xJf "$work/llvm.tar.xz" -C "$work"

# build CONFIG NAME: one program from a fresh tree
build()
{
    rm -rf "$work/src"
    mkdir "$work/src"
    tar -xzf "$out/busybox-w32-$revision.tar.gz" -C "$work/src" --strip-components=1
    make -C "$work/src" "$1" > /dev/null
    make -C "$work/src" -j "$(nproc)"
    cp "$work/src/busybox.exe" "$out/$2-$revision.exe"
}

build mingw64_defconfig busybox-w64
PATH=$work/$llvm/bin:$PATH
build mingw64a_defconfig busybox-w64a
