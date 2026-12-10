"""Run the guest's take command against a file in place of its block device."""

from pathlib import Path
import os
import subprocess
import tempfile


def check(root, script):
    sysfs = root / "sys/block/almda"
    part = sysfs / "almda1"
    part.mkdir(parents=True)
    (part / "start").write_text("8\n")
    (part / "size").write_text("8\n")
    device = root / "disk"
    target = root / "hello"
    guest = root / "take"
    guest.write_text(script.replace("/sys/block/almda", str(sysfs)).replace("/dev/almda", str(device)))
    contents = bytes(range(256)) * 16
    for blocks, tail, succeeds in [(16, b"", False), (24, b"short", False), (24, contents, True)]:
        target.write_bytes(b"previous program")
        (sysfs / "size").write_text(str(blocks) + "\n")
        device.write_bytes(bytes(8192) + tail)
        run = subprocess.run(["sh", guest, "hello"], cwd=root, capture_output=True)
        want = contents if succeeds else b"previous program"
        if (run.returncode == 0) != succeeds or target.read_bytes() != want or list(root.glob(".take.*")):
            raise ValueError(f"take with {len(tail)} trailing bytes: {run.stderr!r}")
    if not os.access(target, os.X_OK):
        raise ValueError("take did not set execute permission")


if __name__ == "__main__":
    scratch = Path("build/tmp").resolve()
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as tmp:
        check(Path(tmp), Path("bin/take").read_text())
    print("passed: take preserves the destination on empty and short tails and installs a complete program")
