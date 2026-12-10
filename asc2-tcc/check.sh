#!/bin/sh
# check.sh BUILD: checks that the compiler of BUILD works from any folder and
# is the same on every host. A copy of it in another folder, started through
# a link by its bare name, must name the copy's folder as its own, find its
# headers and its library there, and define no macro of the host. The
# scratch is a directory of BUILD/tmp, removed on every exit.

set -eu

[ "$#" -eq 1 ] || { echo 'usage: check.sh BUILD' >&2; exit 2; }
build=$1
mkdir -p "$build/tmp"
tmp=$(mktemp -d "$(cd "$build/tmp" && pwd -P)/check.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

fail()
{
    echo "FAILED: $1"
    exit 1
}

mkdir "$tmp/moved" "$tmp/bin" "$tmp/work"
cp -R "$build/tcc" "$build/libtcc1.a" "$build/include" "$tmp/moved"
ln -s ../moved/tcc "$tmp/bin/alm-tcc"
cd "$tmp/work"
PATH=$tmp/bin:$PATH

place=$(alm-tcc -print-search-dirs | sed -n 's/^install: //p')
[ "$place" = "$tmp/moved" ] || fail "the compiler's folder is $place, expected $tmp/moved"
echo "passed: the folder of a moved compiler"

# A header of the compiler, and a division of 64-bit numbers, which the
# compiler leaves to its library
cat > place.c <<'END'
#include <stdarg.h>
#include <stddef.h>

long long quotient(long long a, long long b)
{
    return a / b;
}

void _start(void)
{
    quotient(6, 3);
}
END
alm-tcc -nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000 -o place.elf place.c -ltcc1 ||
    fail "a moved compiler does not find its headers or its library"
echo "passed: the headers and the library of a moved compiler"

cat > host.c <<'END'
#ifndef __alm__
#error missing Alm target macro
#endif
#if defined unix || defined __unix || defined __unix__ || defined __FreeBSD__ || defined __linux__ || defined __linux || defined __APPLE__ || defined _WIN32
#error a macro of the host
#endif
END
alm-tcc -E host.c > /dev/null || fail "the compiler defines a macro of the host"
echo "passed: no macro of the host"
