#!/usr/bin/env python3
"""Keep one board and one disk backup for a complete run of make."""

import errno
import os
from pathlib import Path
import shlex
import socket
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "asc2-bridge" / "host"))
from bridge import sync_to_disk

BENCH = ("127.0.0.1", 41782)
DISK_TARGETS = {"board-suite", "board-kernel", "board-tang-8m", "board-tang-8m-linux"}


def take_bench():
    # An exclusive bind survives exec and spans checkouts without a lock file.
    # There is no listener. Closing the last descriptor releases the port.
    bench = socket.socket()
    try:
        bench.bind(BENCH)
    except OSError as error:
        bench.close()
        if error.errno == errno.EADDRINUSE:
            sys.exit("The bench is busy. Another process holds local port 41782.")
        raise
    return bench


def main(args):
    if args == ["--check"]:
        # An inner make must have inherited the outer run's open socket.
        with socket.fromfd(int(os.environ["ASC2_BENCH_FD"]), socket.AF_INET, socket.SOCK_STREAM) as bench:
            if bench.getsockname() != BENCH:
                sys.exit("Run the board target from the asc2-tests Makefile.")
        return

    split = args.index("--")
    directory, make, *goals = args[:split]
    bridge = args[split + 1:]
    if not bridge or not goals:
        sys.exit("Usage: run.py BACKUP_DIR MAKE BOARD_TARGET... -- BRIDGE_COMMAND...")
    with take_bench() as bench:
        number = subprocess.check_output([*bridge, "board"], text=True).strip()
        if not number or len(number.splitlines()) != 1:
            sys.exit("The bridge did not return a board number.")
        root = Path(directory).resolve()
        root.mkdir(parents=True, exist_ok=True)
        run = Path(tempfile.mkdtemp(prefix="run-", dir=root))
        # A previous run may have created a directory and stopped before its sync.
        device = run.stat().st_dev
        for parent in (root, *root.parents):
            if parent.stat().st_dev != device:
                break
            fd = os.open(parent, os.O_RDONLY)
            try:
                sync_to_disk(fd)
            finally:
                os.close(fd)
        identity = run / "board.id"
        with identity.open("x") as output:
            print(number, file=output)
            output.flush()
            sync_to_disk(output.fileno())
        if DISK_TARGETS.intersection(goals):
            disk = run / "disk.img"
            command = [*bridge, "--board-file", str(identity), "disk"]
            subprocess.run([*command, "get", str(disk)], check=True)
            if not disk.is_file() or not disk.stat().st_size:
                sys.exit("The backup is missing or empty. The board run has stopped.")
            print("Disk saved. To restore it, run " + shlex.join([*command, "put", str(disk)]), flush=True)
        os.environ["ASC2_BOARD_RUN"] = str(run)
        os.environ["ASC2_BOARD_RUN_NAME"] = run.name
        os.environ["ASC2_BENCH_FD"] = str(bench.fileno())
        bench.set_inheritable(True)
        os.execvp(make, [make, "-j1", "--no-print-directory", "-f", "board/suite.mk", *goals])


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except (OSError, KeyError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"Board run failed: {error}")
