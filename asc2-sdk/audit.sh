#!/bin/sh
#
# audit.sh: checks that the programs of a package ask the host for nothing
# but its C library.
#
# Usage: audit.sh sdk_directory
#
# On Linux a program or a shared library of the package may need the
# libraries of glibc listed below, the runtime library of GCC, which every
# system with glibc has, and the shared libraries of the package itself,
# which it must look for from the place of its own file, with a run path
# that starts with $ORIGIN. It may use no symbol of glibc newer than
# 2.28, the glibc of the oldest system that the package serves. The files
# for Alm are ELF files too; the audit takes those whose machine is the
# host's, x86-64 or AArch64.
#
# The script prints a line for each fault and ends with a line of the
# count, or with a failure.

set -eu

GLIBC=2.28
HOST_LIBS="libc.so.6 libm.so.6 libdl.so.2 libpthread.so.0 librt.so.1 libutil.so.1
           libgcc_s.so.1 ld-linux-x86-64.so.2 ld-linux-aarch64.so.1"

if [ $# -ne 1 ] || [ ! -d "$1" ]; then
    echo "Usage: audit.sh sdk_directory" >&2
    exit 2
fi
sdk=$1

list=$(mktemp)
trap 'rm -f "$list"' EXIT
find "$sdk" -type f > "$list"

files=0
faults=0
newest=0
while read -r file; do
    # An ELF file starts with 0x7f and "ELF", and the half-word at byte 18
    # names its machine: 62 is x86-64, and 183 is AArch64
    [ "$(head -c 4 "$file" | od -An -c | tr -d ' ')" = '177ELF' ] || continue
    case $(od -An -tu2 -j18 -N2 "$file" | tr -d ' ') in
        62 | 183) ;;
        *) continue ;;
    esac
    files=$((files + 1))

    dynamic=$(readelf -d "$file" 2> /dev/null) || dynamic=
    for lib in $(printf '%s\n' "$dynamic" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p'); do
        case " $(echo $HOST_LIBS) " in
            *" $lib "*) continue ;;
        esac
        if [ -z "$(find "$sdk" -name "$lib" | head -n 1)" ]; then
            echo "FAILED: $file needs $lib, which is neither of the system nor in the package"
            faults=$((faults + 1))
        fi
    done

    for path in $(printf '%s\n' "$dynamic" | sed -n 's/.*(R[UN]*PATH).*\[\(.*\)\]/\1/p' | tr ':' ' '); do
        case $path in
            '$ORIGIN'*) ;;
            *)
                echo "FAILED: $file looks for its libraries in $path, a folder of the build"
                faults=$((faults + 1))
                ;;
        esac
    done

    version=$(objdump -T "$file" 2> /dev/null | grep -o 'GLIBC_[0-9.]*' | sed 's/GLIBC_//' | sort -V | tail -n 1)
    if [ -n "$version" ]; then
        if [ "$(printf '%s\n' "$version" "$GLIBC" | sort -V | tail -n 1)" != "$GLIBC" ]; then
            echo "FAILED: $file uses a symbol of glibc $version, newer than $GLIBC"
            faults=$((faults + 1))
        fi
        newest=$(printf '%s\n' "$version" "$newest" | sort -V | tail -n 1)
    fi
done < "$list"

if [ $faults -ne 0 ]; then
    echo "FAILED: audit ($faults faults in $files programs and libraries)"
    exit 1
fi
if [ $files -eq 0 ]; then
    echo "FAILED: audit (no program of this host in $sdk)"
    exit 1
fi
echo "passed: audit ($files programs and libraries need glibc $newest at most and nothing else of the host)"
