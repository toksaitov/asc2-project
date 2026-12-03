#!/bin/sh
#
# longcall.sh: links test/longcall.s with ld.lld and --emit-relocs, as the
# programs of `../../user` are linked, and turns it into a flat file. The
# call needs a thunk of the linker, and the flat file must have the pair of
# the thunk's `li` and `lih` among its relocations, or the thunk jumps to
# the linked address of the function after the kernel moves the program.
# The two files are written in a scratch directory of their own under
# `build_dir/tmp`, removed on every exit.
#
# Usage: longcall.sh build_dir llvm_bin_dir

llvm=$2

mkdir -p "$1/tmp" && tmp=$(mktemp -d "$1/tmp/longcall.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

"$llvm/clang" --target=alm -nostdlib -static -Wl,--emit-relocs -Wl,-T,../../user/flat.ld \
    -o "$tmp/longcall.elf" test/longcall.s || exit 1
./alm-elf2flt "$tmp/longcall.elf" "$tmp/longcall.flt" || { echo "FAILED: longcall (no flat file)"; exit 1; }

# The address of the thunk, with the mark of a pair, as the format has it
thunk=$("$llvm/llvm-nm" "$tmp/longcall.elf" | awk '/__AlmLongThunk_far/ { print $1 }')
[ -n "$thunk" ] || { echo "FAILED: longcall (the linker made no thunk)"; exit 1; }
want=$(printf '%08x' $((0x$thunk | 0x80000000)))

# The relocations: a count of big-endian words at an offset, both in the header
start=$(od -A n -t x1 -j 28 -N 4 "$tmp/longcall.flt" | tr -d ' \n')
count=$(od -A n -t x1 -j 32 -N 4 "$tmp/longcall.flt" | tr -d ' \n')
if ! od -A n -v -t x1 -j $((0x$start)) -N $((0x$count * 4)) "$tmp/longcall.flt" |
        tr -d ' \n' | fold -w 8 | grep -qx "$want"; then
    echo "FAILED: longcall (no relocation of the thunk at 0x$thunk among $((0x$count)))"
    exit 1
fi

echo "passed: longcall (the thunk at 0x$thunk is relocated)"
