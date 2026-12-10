"""Check that competing writers and failed adds preserve a KRFFS disk."""

import fcntl
from pathlib import Path
import resource
import signal
import subprocess
import sys
import tempfile


def check(tool, root):
    disk = root / "disk.img"
    first = root / "first"
    second = root / "second"
    first.write_bytes(b"one")
    second.write_bytes(b"two")

    def call(*args, **opts):
        return subprocess.run([tool, *args], capture_output=True, **opts)

    def refused(result, before):
        if result.returncode == 0 or disk.read_bytes() != before:
            raise ValueError("Failed add changed the disk or reported success")

    def limit():
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (1024, 1024))

    call("make", disk, "64", check=True)
    before = disk.read_bytes()
    with disk.open("r+b") as held:
        fcntl.flock(held, fcntl.LOCK_EX)
        refused(call("add", disk, first), before)
    damaged = bytearray(before)
    damaged[-1] ^= 1
    damaged[:4] = b"BAD!"
    disk.write_bytes(damaged)
    refused(call("add", disk, first), damaged)
    disk.write_bytes(before)
    refused(call("add", disk, first, preexec_fn=limit), before)
    if set(root.iterdir()) != {disk, first, second}:
        raise ValueError("Failed add left a staging file")
    writers = [subprocess.Popen([tool, "add", disk, src], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
               for src in (first, second)]
    for child in writers:
        child.communicate(timeout=15)
    if all(child.returncode for child in writers):
        raise ValueError("Neither writer updated the disk")
    for child, src in zip(writers, (first, second)):
        if child.returncode:
            call("add", disk, src, check=True)
        dest = root / ("copy-" + src.name)
        call("get", disk, src.name, dest, check=True)
        if dest.read_bytes() != src.read_bytes():
            raise ValueError(f"Lost update to {src.name}")
    call("check", disk, check=True)


if __name__ == "__main__":
    scratch = Path("build/tmp")
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as tmp:
        check(Path(sys.argv[1]).resolve(), Path(tmp))
    print("passed: locked disk, damaged disk, short write and concurrent adds")
