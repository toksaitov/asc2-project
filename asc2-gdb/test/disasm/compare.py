#!/usr/bin/env python3
"""
Compares the disassembler of GDB with llvm-objdump: for every executable
section of each ELF, `x/Ni` of GDB must print the addresses, instructions
and operands that `llvm-objdump -d -z` prints.

    compare.py GDB LLVM_BIN SET ELF...

Both outputs are normalised before the comparison: the addresses are read as
numbers, the bytes that objdump prints and the `<symbol+offset>` of each line
of GDB are dropped, a symbol after a target is dropped on both sides, and runs
of white space become one space.  A word that is no instruction prints as
`<unknown>` in objdump and as `.word VALUE` in GDB; there the four bytes of
objdump, read little-endian, must give VALUE.

Each side must print every four-byte address of each section, so a word
that both skip is a difference too.  The script prints the number of
instructions, invalid words and differences of the set, and fails on a
difference or when a file gives no instruction.

Under the GNU General Public License, version 3 or later, as GDB is.
SPDX-License-Identifier: GPL-3.0-or-later
"""

import re
import subprocess
import sys

OBJDUMP_LINE = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} ){4})\s*(.*)$")
GDB_LINE = re.compile(r"^(?:=>)?\s+0x([0-9a-f]+)(?:\s<[^>]*>)?:\t(.*)$")
TARGET_SYMBOL = re.compile(r"\s<[^>]*>$")
SHOWN = 10


def run(args):
    result = subprocess.run(args, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"compare.py: Failed to run {args[0]}: {result.stderr.strip()}")
    return result.stdout


def normal(text):
    return " ".join(TARGET_SYMBOL.sub("", text.strip()).split())


def sections(llvm, elf):
    """Returns the name, address and size of each executable section."""
    found = []
    for line in run([f"{llvm}/llvm-readelf", "-SW", elf]).splitlines():
        if "]" not in line or not line.lstrip().startswith("["):
            continue
        fields = line.split("]", 1)[1].split()
        if len(fields) == 10 and "X" in fields[6] and int(fields[4], 16) > 0:
            found.append((fields[0], int(fields[2], 16), int(fields[4], 16)))
    return found


def objdump(llvm, elf, name):
    """Returns the lines of objdump by address: the bytes and the text."""
    lines = {}
    out = run([f"{llvm}/llvm-objdump", "-d", "-z", f"--section={name}", elf])
    for line in out.splitlines():
        m = OBJDUMP_LINE.match(line)
        if m:
            lines[int(m.group(1), 16)] = (bytes.fromhex(m.group(2)), normal(m.group(3)))
    return lines


def gdb(path, elf, found):
    """Returns the lines of GDB by address, for all the sections at once."""
    args = [path, "-nx", "-batch", "-ex", "set width 0", "-ex", "set height 0"]
    for _, addr, size in found:
        args += ["-ex", f"x/{size // 4}i 0x{addr:x}"]
    lines = {}
    for line in run(args + [elf]).splitlines():
        m = GDB_LINE.match(line)
        if m:
            lines[int(m.group(1), 16)] = normal(m.group(2))
    return lines


def compare(addr, size, want, got, diffs):
    """Compares the section of SIZE bytes at ADDR and returns its
    instructions and invalid words."""
    insns = words = 0
    every = set(range(addr, addr + size, 4))
    if size % 4 != 0:
        diffs.append(f"0x{addr:x}: {size} bytes, not a multiple of 4")
    for side, lines in (("objdump", want), ("gdb", got)):
        for a in sorted(every - set(lines)):
            diffs.append(f"0x{a:x}: {side} printed nothing")
        for a in sorted(set(lines) - every):
            diffs.append(f"0x{a:x}: {side} printed a line between words")
    for a in sorted(every & set(want) & set(got)):
        raw, text = want[a]
        if text == "<unknown>":
            value = int.from_bytes(raw, "little")
            if got[a] != f".word 0x{value:08x}":
                diffs.append(f"0x{a:x}: objdump word 0x{value:08x}, gdb {got[a]!r}")
            words += 1
        elif got[a] != text:
            diffs.append(f"0x{a:x}: objdump {text!r}, gdb {got[a]!r}")
        else:
            insns += 1
    return insns, words


def main(argv):
    if len(argv) < 4:
        sys.exit("usage: compare.py GDB LLVM_BIN SET ELF...")
    path, llvm, name, elfs = argv[0], argv[1], argv[2], argv[3:]

    insns = words = 0
    diffs = []
    for elf in elfs:
        found = sections(llvm, elf)
        if not found:
            sys.exit(f"compare.py: Invalid ELF '{elf}': no executable section")
        got = gdb(path, elf, found)
        file_insns = 0
        for section, addr, size in found:
            want = objdump(llvm, elf, section)
            mine = {a: t for a, t in got.items() if addr <= a < addr + size}
            before = len(diffs)
            n, w = compare(addr, size, want, mine, diffs)
            file_insns += n
            words += w
            diffs[before:] = [f"{elf} {section} {d}" for d in diffs[before:]]
        if file_insns == 0:
            diffs.append(f"{elf}: no instruction")
        insns += file_insns

    for d in diffs[:SHOWN]:
        print(d)
    print(f"{name}: {insns} instructions and {words} invalid words in {len(elfs)} files, {len(diffs)} differences")
    return 1 if diffs else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
