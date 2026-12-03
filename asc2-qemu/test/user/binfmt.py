#!/usr/bin/env python3
# binfmt.py RULE ALM_FILE... -- OTHER_FILE...: checks that the binfmt_misc
# rule in the file RULE matches each ALM_FILE and no OTHER_FILE, as the
# kernel matches it: the bytes of the file from the rule's offset, masked,
# equal the rule's magic. Each ALM_FILE is also changed in each field that
# the rule must look at (the class, the byte order, the version, the type
# and the machine) and the changed copy must not match.
#
# SPDX-License-Identifier: GPL-2.0-or-later

import sys

# The fields of an ELF header that the rule must check, each with a value
# that is not Alm's: (name, offset, bytes)
CHANGES = [
    ("64-bit class", 4, b"\x02"),
    ("big-endian", 5, b"\x02"),
    ("version 0", 6, b"\x00"),
    ("relocatable type", 16, b"\x01\x00"),
    ("core type", 16, b"\x04\x00"),
    ("machine RISC-V", 18, b"\xf3\x00"),
    ("machine 0xA5C3", 18, b"\xc3\xa5"),
]


def unescape(text):
    """The bytes of a field of the rule, with its \\xHH escapes."""
    out = bytearray()
    i = 0
    while i < len(text):
        if text.startswith("\\x", i):
            out.append(int(text[i + 2:i + 4], 16))
            i += 4
        else:
            out.append(ord(text[i]))
            i += 1
    return bytes(out)


def read_rule(path):
    """The offset, magic and mask of a rule `:name:M:offset:magic:mask:...`."""
    with open(path) as f:
        lines = [l.strip() for l in f if l.strip() and not l.startswith("#")]
    if len(lines) != 1:
        sys.exit("Invalid rule in %s: %d lines" % (path, len(lines)))
    fields = lines[0].split(":")
    if len(fields) != 8 or fields[2] != "M":
        sys.exit("Invalid rule in %s: '%s'" % (path, lines[0]))
    offset = int(fields[3] or "0")
    magic, mask = unescape(fields[4]), unescape(fields[5])
    if len(mask) != len(magic):
        sys.exit("Invalid rule in %s: the mask and the magic differ in length" % path)
    return offset, magic, mask


def matches(rule, data):
    offset, magic, mask = rule
    head = data[offset:offset + len(magic)]
    if len(head) < len(magic):
        return False
    return all(b & m == g & m for b, m, g in zip(head, mask, magic))


def main():
    args = sys.argv[1:]
    if len(args) < 2 or "--" not in args:
        sys.exit("Usage: binfmt.py RULE ALM_FILE... -- OTHER_FILE...")
    split = args.index("--")
    rule = read_rule(args[0])
    alm, others = args[1:split], args[split + 1:]
    failed = 0
    changed = 0

    for path in alm:
        with open(path, "rb") as f:
            data = f.read(64)
        if not matches(rule, data):
            print("FAILED: %s does not match" % path)
            failed += 1
        for name, offset, value in CHANGES:
            copy = data[:offset] + value + data[offset + len(value):]
            if matches(rule, copy):
                print("FAILED: %s with a %s matches" % (path, name))
                failed += 1
            changed += 1
    for path in others:
        with open(path, "rb") as f:
            data = f.read(64)
        if matches(rule, data):
            print("FAILED: %s matches" % path)
            failed += 1

    print("binfmt.py: %d Alm ELFs match, %d changed copies and %d other files do not, %d FAILED"
          % (len(alm), changed, len(others), failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
