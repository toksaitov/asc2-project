#!/bin/sh
# Under the GNU General Public License, version 3 or later, as GDB is.
# See COPYING3 for the license.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Reads a variable, a function and a line of an unlinked `-g` object in GDB
# and checks them against llvm-nm and llvm-dwarfdump. The DWARF of an object
# holds its addresses as RELA relocations with the value 0 in the section,
# so GDB finds them only when BFD applies R_ALM_32 and the rest.
#
#     reloc.sh GDB LLVM_BIN reloc.c reloc.o

if [ $# -ne 4 ]; then
    echo "usage: reloc.sh GDB LLVM_BIN reloc.c reloc.o" >&2
    exit 1
fi
gdb=$1
llvm=$2
source=$3
object=$4

# GDB lays out the sections of an object one after another from 0; `.data`
# begins where `.text` ends, and a symbol's value counts from its section.
data=$("$gdb" -nx -batch -ex 'maint info sections' "$object" |
    awk '/ \.data / { split($2, r, "->"); print r[1] }')
counter=$("$llvm/llvm-nm" "$object" | awk '$3 == "counter" { print "0x" $1 }')
second=$("$llvm/llvm-nm" "$object" | awk '$3 == "second" { print "0x" $1 }')
line=$(grep -n 'counter += twice' "$source" | cut -d: -f1)
start=$("$llvm/llvm-dwarfdump" --debug-line "$object" |
    awk -v line="$line" '/^0x/ && $2 == line { print $1; exit }')
if [ -z "$data" ] || [ -z "$counter" ] || [ -z "$second" ] ||
   [ -z "$line" ] || [ -z "$start" ]; then
    echo "reloc.sh: Failed to read the expected addresses of '$object'" >&2
    exit 1
fi
counter=$(printf '0x%x' $((data + counter)))
second=$(printf '0x%x' $((second)))
start=$(printf '0x%x' $((start)))

out=$("$gdb" -nx -batch -ex 'info address counter' -ex 'info address second' \
    -ex "info line $(basename "$source"):$line" "$object" 2>&1)

status=0
check()
{
    if ! printf '%s\n' "$out" | grep -qF "$1"; then
        echo "reloc.sh: GDB did not print '$1'" >&2
        status=1
    fi
}
check "Symbol \"counter\" is static storage at address $counter."
check "Symbol \"second\" is a function at address $second."
check "starts at address $start <second+"

if [ $status -ne 0 ]; then
    printf '%s\n' "$out" >&2
    echo "reloc: failed" >&2
    exit 1
fi
echo "reloc: counter at $counter, second at $second, line $line at $start"
