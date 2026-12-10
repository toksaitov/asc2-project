#!/bin/sh
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# Checks what alm-elf-gcc hands to the assembler of LLVM through the `as`
# of `alm-elf-tool.c`: the sections and their alignment, symbols named like
# registers, the relocations of an address, inline assembly and its
# clobber of the flags, files of assembly with and without the
# preprocessor, names with spaces, and the DWARF of `-g`.
#
#     sh test/as.sh
#
# The script needs `make` in this directory and `make` in `../asc2-llvm`.

cd "$(dirname "$0")/.." || exit 1

GCC=${GCC:-build/install/bin/alm-elf-gcc}
LLVM=${LLVM:-../asc2-llvm/build/bin}

fail()
{
    echo "FAILED: as ($1)"
    exit 1
}

# The scratch of this run, a directory of its own under build/tmp, which
# the script removes on every exit. A signal while mktemp runs is held
# until the shell has the path to remove.
mkdir -p build/tmp || exit 1
TMP=
held=
trap '[ -z "$TMP" ] || rm -rf "$TMP"' EXIT
trap 'held=1' HUP INT TERM
TMP=$(trap '' HUP INT TERM; mktemp -d "$(pwd)/build/tmp/as.XXXXXX") || exit 1
trap 'exit 1' HUP INT TERM
[ -z "$held" ] || exit 1

# GCC calls the assembler among the tools of its own prefix, which it
# reaches from the folder of its library
"$GCC" -v -O2 -c -o $TMP/data.o test/as/data.c 2> $TMP/v.log || fail data.c
assembler=$("$GCC" -print-prog-name=as) || fail as
[ -x "$assembler" ] || fail as
python3 - "$assembler" "$TMP/v.log" <<'END' || fail as
import os
import sys
with open(sys.argv[2]) as log:
    for line in log:
        command = line.strip().split(" -", 1)[0].strip('"')
        if os.path.isfile(command) and os.path.samefile(command, sys.argv[1]):
            sys.exit(0)
sys.exit(1)
END

# The sections of code, data, zeroed data and constants
"$LLVM/llvm-readelf" -S $TMP/data.o > $TMP/sections.log || fail readelf
for s in .text .data .bss .rodata; do
    grep -q "\] $s " $TMP/sections.log || fail "section $s"
done

# A long long is aligned to 8 bytes. In the order of the source, the int
# sp lies before it, so the long long is at 8, after 4 bytes of padding,
# and .data is aligned to 8.
"$GCC" -O2 -fno-toplevel-reorder -c -o $TMP/order.o test/as/data.c || \
    fail "data.c in order"
"$LLVM/llvm-readelf" -S $TMP/order.o | \
    awk '{ for (i = 1; i < NF; i++) if ($i == ".data") print $NF }' \
    > $TMP/align.log
test "$(cat $TMP/align.log)" = 8 ||
    fail ".data aligned to $(cat $TMP/align.log)"
"$LLVM/llvm-nm" $TMP/order.o > $TMP/order.log || fail "nm in order"
grep -q '^00000000 D sp$' $TMP/order.log || fail 'sp at 0'
grep -q '^00000008 D wide$' $TMP/order.log || fail 'wide at 8'

# A symbol named like a register of each family is quoted, defined and
# referred to
"$GCC" -O2 -S -o $TMP/data.s test/as/data.c || fail data.s
"$LLVM/llvm-nm" $TMP/data.o > $TMP/nm.log || fail nm
"$LLVM/llvm-readelf" -r $TMP/data.o > $TMP/relocs.log || fail relocs
for r in sp cr8 w2 x0; do
    grep -q "\"$r\"" $TMP/data.s || fail "\"$r\" quoted"
    grep -q " [DB] $r\$" $TMP/nm.log || fail "$r defined"
    grep -q "R_ALM_LO16 .* $r + 0" $TMP/relocs.log || fail "$r referred to"
done

# The address of a global is two relocations, the low and the high half
grep -q 'R_ALM_LO16 .* counter + 0' $TMP/relocs.log || fail R_ALM_LO16
grep -q 'R_ALM_HI16 .* counter + 0' $TMP/relocs.log || fail R_ALM_HI16

# Inline assembly reaches the object
"$LLVM/llvm-objdump" -d $TMP/data.o > $TMP/data.dis || fail objdump
grep -A8 '<pause>:' $TMP/data.dis | grep -q 'nop$' || fail 'inline nop'

# The clobber "cc" of an asm statement is a clobber of the flags in RTL
"$GCC" -O2 -c -fdump-rtl-expand=$TMP/expand.rtl -o $TMP/expand.o \
    test/as/data.c || fail "data.c expand"
awk '/^;; Function / { on = ($3 == "flags_asm") } on' $TMP/expand.rtl | \
    grep -q 'clobber (reg:CC 12 flags)' || fail '"cc" clobbers no flags'

# A file of assembly, as it is and through the preprocessor
"$GCC" -c -o $TMP/plain.o test/as/plain.s || fail plain.s
"$LLVM/llvm-objdump" -d $TMP/plain.o | grep -q 'li	0x2a r0' || fail 'plain li'
"$GCC" -c -o $TMP/macro.o test/as/macro.S || fail macro.S
"$LLVM/llvm-objdump" -d $TMP/macro.o | grep -q 'li	0x2b r0' || fail 'macro li'

# A file and an include directory with spaces in their names, the
# directory given apart from -I and joined to it
mkdir "$TMP/inc dir" || fail "inc dir"
cp test/as/include.s "$TMP/two words.s" || fail "two words.s"
cp test/as/body.s "$TMP/inc dir/body.s" || fail body.s
for i in "-Wa,-I,$TMP/inc dir" "-Wa,-I$TMP/inc dir"; do
    rm -f "$TMP/two words.o"
    "$GCC" -c "$i" -o "$TMP/two words.o" "$TMP/two words.s" || \
        fail "two words.s with $i"
    "$LLVM/llvm-objdump" -d "$TMP/two words.o" | grep -q 'li	0x2c r0' || \
        fail "included li with $i"
done

# Without optimization, -g writes .loc and .cfi_* for the assembler
"$GCC" -g -S -o $TMP/debug.s test/as/data.c || fail debug.s
grep -q '^	\.loc 1 ' $TMP/debug.s || fail .loc
grep -q '^	\.cfi_startproc' $TMP/debug.s || fail .cfi_startproc

# With and without optimization, the DWARF reads back and verifies
for o in -O0 -O2; do
    "$GCC" $o -g -c -o $TMP/debug.o test/as/data.c || fail "$o -g"
    "$LLVM/llvm-dwarfdump" --verify $TMP/debug.o > /dev/null 2>&1 || \
        fail "$o verify"
    "$LLVM/llvm-dwarfdump" --debug-line $TMP/debug.o | \
        grep -q 'name: "data.c"' || fail "$o .debug_line"
    "$LLVM/llvm-dwarfdump" --debug-info $TMP/debug.o | \
        grep -q 'DW_AT_name.*("sum")' || fail "$o .debug_info"
    # The rows of the FDE unwind the prologue: lr saved at the CFA less 4
    # once it is pushed, and the CFA kept by fp once fp is set
    "$LLVM/llvm-dwarfdump" --debug-frame $TMP/debug.o > $TMP/frame.log \
        2> $TMP/frame.err || fail "$o .debug_frame"
    test ! -s $TMP/frame.err || fail "$o .debug_frame errors"
    grep -q 'CFA=SP+4: LR=\[CFA-4\]' $TMP/frame.log || fail "$o lr saved"
    grep -q 'CFA=FP+8: FP=\[CFA-8\], LR=\[CFA-4\]' $TMP/frame.log || \
        fail "$o CFA at fp"
done
echo "passed: as"
