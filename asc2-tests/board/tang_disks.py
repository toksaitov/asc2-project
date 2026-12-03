#!/usr/bin/env python3
"""Refuse two disk outputs that name the same file or overlap the run logs."""

import os
import sys

def place(path):
    return os.path.realpath(os.path.dirname(path) or "."), os.path.basename(path).lower()


def same_folder(a, b):
    if os.path.isdir(a) and os.path.isdir(b):
        return os.path.samefile(a, b)
    return a.lower() == b.lower()


disks = sys.argv[1:3]
run = os.path.realpath(sys.argv[3])
(fa, na), (fb, nb) = place(disks[0]), place(disks[1])
if all(os.path.exists(d) for d in disks) and os.path.samefile(*disks):
    sys.exit(f"{disks[0]} and {disks[1]} are one file, which the second disk would replace")
if same_folder(fa, fb) and na == nb:
    sys.exit(f"{disks[0]} and {disks[1]} name one place, where the second disk would replace the first")
for disk in disks:
    if os.path.commonpath((os.path.realpath(disk).lower(), run.lower())) == run.lower():
        sys.exit(f"{disk} is inside the directory reserved for the session logs")
