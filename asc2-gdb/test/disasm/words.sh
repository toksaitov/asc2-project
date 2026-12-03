#!/bin/sh
# Under the GNU General Public License, version 3 or later, as GDB is.
# See COPYING3 for the license.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Checks the instruction words that BFD relocates against those that ld.lld
# writes. words.o is linked with its sections apart, so that its jumps go
# backward and forward across them, and `relocate` must give every word of
# the ELF with no refusal. errors.o holds a misaligned jump and one out of
# range: ld.lld must report both, and BFD must refuse both.
#
#     words.sh RELOCATE LLVM_BIN words.o errors.o

if [ $# -ne 4 ]; then
    echo "usage: words.sh RELOCATE LLVM_BIN words.o errors.o" >&2
    exit 1
fi
relocate=$1
llvm=$2
words=$3
errors=$4
out=${words%.o}

if ! "$llvm/ld.lld" -e 0 --section-start=.lower=0x20000 -Ttext=0x30000 \
        --section-start=.upper=0x40000 -Tdata=0x5fff8 -o "$out.elf" "$words"; then
    echo "words.sh: Failed to link '$words'" >&2
    exit 1
fi
if ! "$relocate" "$words" "$out.elf"; then
    echo "words: failed" >&2
    exit 1
fi

# An ordinary link of errors.o must fail. --noinhibit-exec then makes the
# errors of ld.lld warnings and writes the ELF, whose sections give
# `relocate` their addresses, and `relocate` must exit 1 for its refusals.
out=${errors%.o}
status=0
if "$llvm/ld.lld" -e 0 -Ttext=0x30000 -Tdata=0x31000 \
        --section-start=.far=0x60000 -o "$out.elf" "$errors" 2> /dev/null; then
    echo "words.sh: ld.lld linked '$errors' with no error" >&2
    status=1
fi
lld=$("$llvm/ld.lld" --noinhibit-exec -e 0 -Ttext=0x30000 -Tdata=0x31000 \
    --section-start=.far=0x60000 -o "$out.elf" "$errors" 2>&1)
got=$("$relocate" "$errors" "$out.elf")
code=$?
if [ $code -ne 1 ]; then
    echo "words.sh: relocate exited $code on '$errors', 1 expected" >&2
    status=1
fi

check()
{
    if ! printf '%s\n' "$2" | grep -qF "$3"; then
        echo "words.sh: $1 did not print '$3'" >&2
        status=1
    fi
}
check ld.lld "$lld" "(.text+0x0): improper alignment for relocation R_ALM_REL16"
check ld.lld "$lld" "(.text+0x4): relocation R_ALM_REL16 out of range"
check relocate "$got" "relocate: .text+0x0 R_ALM_REL16 against odd: the target is not a multiple of 4 bytes away"
check relocate "$got" "relocate: .text+0x4 R_ALM_REL16 against far: the target is out of range"
check relocate "$got" ", 2 refused, 0 differences"

if [ $status -ne 0 ]; then
    printf '%s\n' "$lld" "$got" >&2
    echo "words: failed" >&2
    exit 1
fi
printf '%s\n' "$got" | tail -n 1
