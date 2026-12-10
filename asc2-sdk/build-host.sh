#!/bin/sh
# Build or collect one host in its native environment. CI mounts Linux at /w.
set -eu
action=$1
host=$2
version=$3
commit=$4
jobs=${SDK_JOBS:-4}
case $host in
macos-*) export CC=clang CXX=clang++ MACOSX_DEPLOYMENT_TARGET=14.0 ;;
windows-*) export CC=clang CXX=clang++ STRIP=llvm-strip
    SDK_MINGW_BIN=$(cygpath -aw "$MINGW_PREFIX/bin")
    export SDK_MINGW_BIN
    ;;
esac
build=asc2-sdk/build
sdk_make()
{
    make -C asc2-sdk "$@" JOBS="$jobs" CHIP_DIR="$PWD/_chip" STRIP="${STRIP:-strip}"
}
case $action in
build)
    mkdir -p "$build/parts" "$build/sources"
    # The two caches can be evicted independently.
    if [ ! -d "$build/parts/llvm" ] || { [ "$host" = linux-x86_64 ] &&
        [ ! -d "$build/parts/alm" ] && [ ! -x asc2-llvm/build/bin/clang ]; }; then
        sdk_make llvm
        if [ "$host" = windows-arm64 ]; then
            if ! sdk_make gcc; then
                mkdir -p "$build/parts/gcc"
                touch "$build/parts/gcc/use-x64-gcc"
            fi
        else
            sdk_make gcc
        fi
        sdk_make gdb qemu
    fi
    sdk_make tools runtime
    if [ "$host" = linux-x86_64 ] && [ ! -d "$build/parts/alm" ]; then
        sdk_make alm
    fi
    if [ "$host" = windows-x86_64 ]; then
        mkdir -p "$build/fallback"
        cp -R "$build/parts/gcc" "$build/fallback/"
        python3 asc2-sdk/native.py "$build/fallback/gcc" "$build"
    fi
    python3 asc2-sdk/sources.py "$host" "$build" "$build/dist"
    ;;
package)
    sdk_make collect HOST="$host" VERSION="$version" COMMIT="$commit"
    sdk_make archive HOST="$host" VERSION="$version" COMMIT="$commit"
    ;;
*) exit 2 ;;
esac
