#!/usr/bin/env python3
"""Reserve a new output directory for a Tiny Tapeout project."""

import os
from pathlib import Path
import sys


def reserve(output, chip):
    if ".." in output.parts:
        raise ValueError("name PROJECT_DIR without ..")
    destination = output.resolve()
    if any(part.lower() == ".git" for part in destination.parts):
        raise ValueError("PROJECT_DIR is in git metadata")
    for parent in (destination, *destination.parents):
        if parent.exists() and parent.samefile(chip):
            raise ValueError("PROJECT_DIR is in the frozen chip tree")
    output.parent.mkdir(parents=True, exist_ok=True)
    # mkdir reserves the name in one operation. A previous run keeps its files.
    os.mkdir(output)


if __name__ == "__main__":
    try:
        reserve(Path(sys.argv[1]), Path(sys.argv[2]))
    except FileExistsError:
        sys.exit(f"PROJECT_DIR already exists: {sys.argv[1]}. Choose a new directory.")
    except (OSError, ValueError) as error:
        sys.exit(str(error))
