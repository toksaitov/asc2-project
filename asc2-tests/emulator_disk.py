"""Run the terminal emulator with a real disk image and a pseudo-terminal."""

from contextlib import contextmanager
import fcntl
import os
from pathlib import Path
import pty
import select
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import time


@contextmanager
def machine(*args):
    master, slave = pty.openpty()
    try:
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 80, 220, 0, 0))
        child = subprocess.Popen(args, stdin=slave, stdout=slave, stderr=slave,
                                 env=dict(os.environ, TERM="xterm"))
        try:
            yield child, master
        finally:
            if child.poll() is None:
                child.kill()
            child.wait()
    finally:
        os.close(master)
        os.close(slave)


def wait_for_output(child, terminal, text):
    output = bytearray()
    end = time.monotonic() + 15
    while text not in output:
        left = end - time.monotonic()
        if left <= 0 or child.poll() is not None or not select.select([terminal], [], [], left)[0]:
            sys.exit(f"The emulator did not print {text!r}")
        output.extend(os.read(terminal, 65536))


def leave(child, terminal):
    child.send_signal(signal.SIGINT)
    end = time.monotonic() + 5
    while child.poll() is None:
        if time.monotonic() >= end:
            sys.exit("The emulator did not exit")
        if select.select([terminal], [], [], 0.05)[0]:
            os.read(terminal, 65536)
    if child.returncode != 0:
        sys.exit("The emulator failed to save its disk")


def check(emulator, assembler, folder):
    image = folder / "program.bin"
    disk = folder / "disk.img"
    alias = folder / "second.img"
    blank = bytes(4 * 4096)
    disk.write_bytes(blank)
    os.link(disk, alias)
    subprocess.run([assembler, "board/disk.s", image], check=True)
    stamp = disk.stat().st_mtime_ns
    with machine(emulator, "-p", "-d", disk, image) as (first, terminal):
        wait_for_output(first, terminal, b"Paused")
        with machine(emulator, "-p", "-d", alias, image) as (second, output):
            try:
                status = second.wait(timeout=3)
            except subprocess.TimeoutExpired:
                sys.exit("A second emulator took the open disk")
            if status == 0 or not select.select([output], [], [], 0)[0] or b"Disk image is in use" not in os.read(output, 4096):
                sys.exit("The second emulator did not report the disk in use")
        leave(first, terminal)
    if disk.stat().st_mtime_ns != stamp or disk.read_bytes() != blank:
        sys.exit("The paused emulator wrote to the disk")
    with machine(emulator, "-d", disk, image) as (writer, terminal):
        wait_for_output(writer, terminal, b"disk: done")
        leave(writer, terminal)
    saved = disk.read_bytes()
    if len(saved) != len(blank) or saved[:3 * 4096] != blank[:3 * 4096]:
        sys.exit("A write to sector three changed the rest of the disk")
    words = struct.unpack_from("<1024I", saved, 3 * 4096)
    if any(word != ((words[0] + 0x101 * i) & 0xffffffff) for i, word in enumerate(words)):
        sys.exit("Sector three did not retain the words the guest wrote")


if __name__ == "__main__":
    scratch = Path("build/tmp")
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as folder:
        check(sys.argv[1], sys.argv[2], Path(folder))
    print("passed: the terminal emulator preserves the disk and refuses a second writer")
