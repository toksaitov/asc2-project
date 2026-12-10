#!/usr/bin/env python3
"""Runs a program on the board through the bridge.

The bridge is the firmware of the Pico next to the chip. Its USB serial port
carries the console of the chip, and Ctrl-A starts a line for its monitor.

    bridge.py run IMAGE              load a firmware image, run it, and be its terminal
    bridge.py run IMAGE --for 2      the same, but show the output of 2 seconds and leave
    bridge.py check IMAGE EXPECT     run a firmware image and compare what it prints with the file EXPECT
    bridge.py check IMAGE EXPECT --steps TRACE
                                     the same, but first run the instructions of the emulator's TRACE one at a time;
                                     with --regs the debug port of the chip is read around every step
    bridge.py check IMAGE EXPECT --lock
                                     the same, for a program that locks the debug port of the chip: the port must
                                     be open before the program starts and locked after its last line
    bridge.py check IMAGE EXPECT --keys "1c f0 1c"
                                     the same, with these bytes sent to the program as a keyboard sends them
    bridge.py term                   be the terminal of the program that runs
    bridge.py raw                    switch the console into the raw mode and join it with stdin and stdout, byte for
                                     byte, until stdin closes: for GDB's `target remote | bridge.py raw`
    bridge.py cmd "stat"             give the monitor one line and show its answer
    bridge.py disk put IMAGE         write a disk image into the flash of the Pico
    bridge.py save IMAGE             keep a firmware image in the flash of the Pico: the Pico runs it at every power-up
    bridge.py disk get IMAGE         read the disk of the Pico into a file

In the terminal Ctrl-] leaves, and Ctrl-A starts a line for the monitor.

The disk commands need `picotool`. It restarts the Pico, so the program that
was loaded is gone after them.
"""

import argparse
import csv
import difflib
import errno
import glob
import os
import re
import select
import shutil
import subprocess
import sys
import tempfile
import time
import zlib

if os.name == "nt":
    import ctypes
    import msvcrt
    import serial
    from serial.tools import list_ports
else:
    import fcntl
    import termios
    import tty

MONITOR_KEY = b"\x01"
PROMPT = b"\r\nbridge> " # what the monitor prints when it has got its key
LEAVE_KEY = 0x1d         # Ctrl-]
PORTS = "/dev/cu.usbmodem*"
RESTART_SECONDS = 20     # longest wait for a Pico that picotool has restarted
LOADER_SECONDS = 3       # time that the Pico takes to come up in its boot loader
PICOTOOL_SECONDS = 90    # the longest that a call of picotool may take


class BridgeError(Exception):
    pass


def pico_ports():
    if os.name == "nt":
        return sorted(p.device for p in list_ports.comports() if p.vid == 0x2e8a)
    if sys.platform.startswith("linux"):
        return sorted(glob.glob("/dev/serial/by-id/usb-Raspberry_Pi_Pico*"))
    return sorted(glob.glob(PORTS))


class Bridge:
    def __init__(self, port=None):
        if port is None:
            ports = pico_ports()
            if len(ports) != 1:
                raise BridgeError(f"Expected one serial port of a Pico, found {ports}")
            port = ports[0]
        if os.name == "nt":
            self.serial = serial.Serial(port, 115200, timeout=0, write_timeout=30)
        else:
            self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY)
            # TCSANOW: the default, TCSAFLUSH, drops what the bridge sent as the port
            # opened, such as its line on a failed test of the wires
            # A port that goes as it is set up, as after a restart of the Pico, is a BridgeError, which a wait
            # for the board goes on through; termios.error is no OSError
            try:
                tty.setraw(self.fd, termios.TCSANOW)
                attrs = termios.tcgetattr(self.fd)
                attrs[4] = attrs[5] = termios.B115200
                termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
            except termios.error as error:
                os.close(self.fd)
                raise BridgeError(f"The serial port {port} could not be set up: {error}") from None
        self.buf = b""     # bytes that have come and are not looked at yet
        self.printed = b"" # bytes that the program printed before a command of the monitor

    def close(self):
        if os.name == "nt":
            self.serial.close()
        else:
            os.close(self.fd)

    def receive(self, timeout):
        if os.name == "nt":
            self.serial.timeout = timeout
            return self.serial.read(max(1, self.serial.in_waiting))
        if select.select([self.fd], [], [], timeout)[0]:
            return os.read(self.fd, 65536)
        return b""

    def read(self, timeout):
        """Returns the bytes that have come, or b"" after `timeout` seconds without any."""
        # What the program printed around the commands of the monitor comes first
        if self.printed or self.buf:
            data = self.printed + self.buf
            self.printed = self.buf = b""
            return data
        return self.receive(timeout)

    def forget(self):
        """Drops what has been printed until now: it is not the output of the program that starts."""
        self.printed = b""

    def write(self, data):
        if os.name == "nt":
            self.serial.write(data)
            return
        while data:
            data = data[os.write(self.fd, data):]

    def answer(self, timeout=5.0):
        """Waits for the monitor's answer; returns the lines before it and the answer."""
        lines = []
        end = time.time() + timeout
        while time.time() < end:
            while b"\n" in self.buf:
                raw, self.buf = self.buf.split(b"\n", 1)
                text = raw.decode(errors="replace").strip()
                if text.startswith("ok") or text.startswith("err"):
                    return lines, text
                if text and not text.startswith("bridge>"):
                    lines.append(text)
            self.buf += self.receive(0.05)
        raise BridgeError("The bridge has not answered")

    def command(self, line, timeout=5.0):
        """Gives the monitor one line; returns the lines before its answer and the answer.

        The bytes that came before the monitor's prompt are output of the program and are kept for `read`.
        The monitor prints nothing of the program between its prompt and its answer.
        """
        self.write(MONITOR_KEY + line.encode() + b"\n")

        # The prompt, and after it the line as the monitor repeats it
        end = time.time() + timeout
        while PROMPT not in self.buf or b"\n" not in self.buf.split(PROMPT, 1)[1]:
            if time.time() > end:
                raise BridgeError("The bridge has not answered")
            self.buf += self.receive(0.05)
        printed, rest = self.buf.split(PROMPT, 1)
        self.printed += printed
        self.buf = rest.split(b"\n", 1)[1]

        return self.answer(timeout)

    def must(self, line, timeout=5.0):
        lines, text = self.command(line, timeout)
        if not text.startswith("ok"):
            raise BridgeError(f"The bridge refused '{line}': {text}")
        return lines, text

    def load(self, path):
        with open(path, "rb") as image_file:
            image = image_file.read()
        if image.startswith(b"\x7fELF"):
            with tempfile.TemporaryDirectory() as folder:
                binary = os.path.join(folder, "program.bin")
                _, stat = self.must("stat")
                size = re.search(r"\bram_size=(\d+)\b", stat)
                # Older bridge firmware reports no capacity and uses the plain image layout.
                ram = ["--ram", size[1]] if size else []
                convert = subprocess.run(["asc_elf2fw", *ram, path, binary])
                if convert.returncode:
                    raise BridgeError(f"Cannot load {path} as firmware")
                with open(binary, "rb") as converted:
                    image = converted.read()

        self.buf = b""
        self.write(MONITOR_KEY + f"load {len(image)}\n".encode())
        _, text = self.answer()
        if text != "ok send":
            raise BridgeError(f"The bridge refused the image: {text}")

        self.write(image)
        _, text = self.answer(timeout=30.0)
        if not text.startswith("ok"):
            raise BridgeError(f"The bridge refused the image: {text}")
        if text.split("crc=")[-1] != f"{zlib.crc32(image):08x}":
            raise BridgeError(f"The image arrived with other bytes: {text}")
        return text


def show(data):
    sys.stdout.buffer.write(data)
    sys.stdout.buffer.flush()


def terminal(bridge):
    """Joins the keyboard and the screen with the console of the chip until Ctrl-]."""
    if os.name == "nt":
        while True:
            show(bridge.read(0.02))
            if msvcrt.kbhit():
                key = msvcrt.getwch()
                if ord(key) == LEAVE_KEY:
                    return
                bridge.write(key.encode())
    stdin = sys.stdin.fileno()
    saved = termios.tcgetattr(stdin)
    try:
        tty.setraw(stdin)
        show(bridge.read(0))
        while True:
            ready = select.select([stdin, bridge.fd], [], [])[0]
            if bridge.fd in ready:
                show(bridge.read(0))
            if stdin in ready:
                keys = os.read(stdin, 1024)
                if LEAVE_KEY in keys:
                    break
                bridge.write(keys)
    finally:
        termios.tcsetattr(stdin, termios.TCSADRAIN, saved)
        print()


def relay(bridge):
    """Joins stdin and stdout with the console of the chip, byte for byte, until stdin closes."""
    if os.name == "nt":
        import threading
        from queue import Empty, Queue
        keys = Queue()

        def read_pipe():
            while True:
                data = os.read(sys.stdin.fileno(), 4096)
                keys.put(data)
                if not data:
                    return

        threading.Thread(target=read_pipe, daemon=True).start()
        while True:
            show(bridge.read(0.02))
            try:
                data = keys.get_nowait()
            except Empty:
                continue
            if not data:
                return
            bridge.write(data)
    stdin = sys.stdin.fileno()
    show(bridge.read(0))
    while True:
        ready = select.select([stdin, bridge.fd], [], [])[0]
        if bridge.fd in ready:
            show(bridge.read(0))
        if stdin in ready:
            data = os.read(stdin, 4096)
            if not data:
                break
            bridge.write(data)


def watch(bridge, seconds, text):
    """Shows what the chip prints for `seconds`; `text` is typed after the first half second."""
    end = time.time() + seconds
    type_at = time.time() + 0.5
    while time.time() < end:
        if text is not None and time.time() >= type_at:
            bridge.write(text)
            text = None
        show(bridge.read(0.05))


def numbers_of(stat):
    """Returns the numbers of the monitor's answer to `stat` by their names."""
    return dict(pair.split("=") for pair in stat.split()[2:])


def fetches_of(lines):
    """Returns the address and the instruction of every fetch among the lines that `step` has printed.

    Both are text in hex, as the monitor prints them: `fetch 800000: 00000990`.
    """
    fetches = []
    for line in lines:
        kind, address, value = line.split(maxsplit=2)
        if kind == "fetch":
            fetches.append((address.rstrip(":"), value))
    return fetches


# The registers that the debug port shows, by their names in a trace of the emulator and in the answer of `regs`
REG_NAMES = ("r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "fp", "ksp", "lr", "usp", "cr1", "cr2", "cr3", "cr4")

# The FPGA of the 8 MB build pairs with the bridge when the chip's reset ends: it writes PAIR_WORD to the
# bridge's place OWN_PAIR, with HDR_OWN in the header, which a request of the chip never has. See
# ../../asc2-targets/tang-nano-20k/Readme.md, "How the Bridge Reaches RAM".
HDR_WRITE = 0x80
HDR_OWN = 0x02
OWN_PAIR = 0xfe0000
PAIR_WORD = 0xa5010080


def check_regs(bridge, expected):
    """Steps through the instructions of `expected` with a look at the debug port around each one.

    Before a step the port must show the address of the instruction in `ip`, and after it the instruction
    itself, with the CPU at rest between two instructions, and every register with the value that the
    emulator has after the same instruction. Returns the lines of all steps and None, or None and what
    went wrong.
    """
    lines = []
    for number, (address, inst, registers) in enumerate(expected):
        before = numbers_of(bridge.must("regs")[1])
        if int(before["ip"], 16) & 0x7fffffff != int(address, 16) or before["at_rest"] != "1":
            return None, (f"before step {number} the debug port shows ip {before['ip']} and at_rest {before['at_rest']}, "
                          f"and the emulator is at {address}")
        lines += bridge.must("step", timeout=30.0)[0]
        after = numbers_of(bridge.must("regs")[1])
        if after["inst"] != inst or after["at_rest"] != "1":
            return None, (f"after step {number} the debug port shows the instruction {after['inst']} and at_rest "
                          f"{after['at_rest']}, and the emulator has run {inst}")
        for name, wanted in registers.items():
            if name not in after:
                return None, f"the debug port does not show {name}; the firmware or the chip is an older one"
            if int(after[name], 16) != wanted:
                return None, (f"after step {number} the debug port shows {name} {after[name]}, "
                              f"and the emulator has {wanted:08x}")
    return lines, None


def chip_requests(bridge):
    """Returns how many requests the chip has sent since its reset, its repeats among them.

    The FPGA of the 8 MB build sends transactions of its own on the same wires, and `stat` counts them in
    `requests`. A bridge with the 8 MB mode keeps them out of `trace`. A bridge without it gets only the
    pairing write, answers it as a request of the chip, with ERROR, and keeps it in `trace`; it is left
    out here. `trace` shows a repeat once, so the repeats of `stat` are added.
    """
    lines, answer = bridge.must("trace")
    count = int(answer.split()[2]) + int(numbers_of(bridge.must("stat")[1])["repeats"])
    for line in lines:
        _, _, header, _, address, _, data, _, _ = line.split()
        if (int(header, 16) & (HDR_WRITE | HDR_OWN) == HDR_WRITE | HDR_OWN
                and int(address, 16) == OWN_PAIR and int(data, 16) == PAIR_WORD):
            count -= 1
    return count


def check_steps(bridge, trace, with_regs):
    """Starts the loaded image with its CPU held and steps through it; returns None, or what went wrong.

    `trace` is a trace of the emulator: a line of names, and a line of values for every instruction. The
    chip must fetch the same instructions from the same addresses, one at a step. The address is the
    physical one, so the instructions must run without paging. The program is then let go, stopped in the
    middle of its run, stepped once more, and let go again. With `with_regs` the debug port of the chip is
    read around every step, see `check_regs`.
    """
    with open(trace, newline="") as trace_file:
        rows = list(csv.DictReader(trace_file))
    expected = [(f"{int(row['ip'], 16) & 0x7fffffff:08x}", row["inst"]) for row in rows]
    # The chip keeps the page part of cr3 alone
    shown = [{name: int(row[name], 16) & (0xfffff000 if name == "cr3" else 0xffffffff) for name in REG_NAMES}
             for row in rows]

    bridge.must("run stopped")
    bridge.forget()
    time.sleep(0.2)
    requests = chip_requests(bridge)
    if requests != 0:
        return f"the CPU has sent {requests} requests although it is held from the start"

    if with_regs:
        lines, error = check_regs(bridge, [step + (registers,) for step, registers in zip(expected, shown)])
        if error is not None:
            return error
    else:
        lines, _ = bridge.must(f"step {len(expected)}", timeout=30.0)
    fetched = fetches_of(lines)
    for number, (wanted, got) in enumerate(zip(expected, fetched)):
        if wanted != got:
            return (f"step {number} ran the instruction {got[1]} at {got[0]}, "
                    f"and the emulator runs {wanted[1]} at {wanted[0]}")
    if len(fetched) != len(expected):
        return f"{len(expected)} steps ran {len(fetched)} instructions"

    bridge.must("go")
    time.sleep(0.5)
    bridge.must("stop")
    before = chip_requests(bridge)
    time.sleep(0.2)
    after = numbers_of(bridge.must("stat")[1])
    if chip_requests(bridge) != before:
        return "the chip sends requests after `stop`"
    lines, _ = bridge.must("step")
    stepped = numbers_of(bridge.must("stat")[1])
    if len(fetches_of(lines)) != 1 or int(stepped["fetches"]) != int(after["fetches"]) + 1:
        return "a step in the middle of the run did not run one instruction"
    bridge.must("go")
    return None


def parse_press(text):
    """A press of `--press`: the time in seconds, and the length in milliseconds or None for the usual one."""
    at, _, length = text.partition(":")
    return float(at), int(length) if length else None


def check(bridge, image, expect, seconds, clock, typed, trace, keys, with_regs, frame=None, presses=None,
          with_lock=False):
    """Runs an image and compares its output with the file `expect`; returns True if they are equal.

    `typed` is None or a file with bytes that are typed to the program. They are sent at once: the bridge
    keeps them until the program reads. `trace` is None or a trace of the emulator for `check_steps`, and
    `with_regs` says whether the steps also read the debug port.
    `keys` is None or bytes in hex for the keyboard of the chip. The bridge sends them a moment after the
    start, when the program waits for them: the keyboard controller keeps one byte.
    `frame` is None or a file with what the screen must show at the end, as the runner of the emulator
    writes it. `presses` is None or the times in seconds after the start at which the bridge presses the
    push button. `with_lock` says that the program locks the debug port: the port must be open while the CPU
    is held before its first instruction, and locked after the run.
    """
    with open(expect, "rb") as expect_file:
        expected = expect_file.read()

    name = os.path.splitext(os.path.basename(image))[0]
    if typed is not None:
        name += " with " + os.path.basename(typed)
    if trace is not None:
        name += " with steps and the debug port" if with_regs else " with steps"
    if keys is not None:
        name += " with a keyboard"
    if presses is not None:
        name += " with the button"
    if frame is not None:
        name += " with the screen"
    if with_lock:
        name += " with the lock of the debug port"

    bridge.must("halt")
    bridge.load(image)
    if clock is not None:
        bridge.must(f"clock {clock}")
    if trace is None and with_lock:
        bridge.must("run stopped")
        port = numbers_of(bridge.must("regs")[1])
        if port.get("locked") != "0":
            print(f"FAILED: {name} on the board: after a reset the debug port does not show an open port")
            bridge.must("halt")
            return False
        bridge.must("go")
        bridge.forget()
    elif trace is None:
        bridge.must("run")
        bridge.forget()
    else:
        error = check_steps(bridge, trace, with_regs)
        if error is not None:
            print(f"FAILED: {name} on the board: {error}")
            bridge.must("halt")
            return False
    if typed is not None:
        with open(typed, "rb") as typed_file:
            bridge.write(typed_file.read())
    if keys is not None:
        time.sleep(0.3)
        bridge.must(f"key {keys}")

    # The run is over when the whole output has come and nothing has followed it for a while
    got = b""
    start = time.time()
    end = start + seconds
    quiet_since = None
    presses = sorted(presses) if presses is not None else []
    while time.time() < end:
        if presses and time.time() - start >= presses[0][0]:
            length_ms = presses.pop(0)[1]
            bridge.must("press" if length_ms is None else f"press {length_ms}")
        data = bridge.read(0.05)
        got += data
        printed = got.replace(b"\r\n", b"\n")
        if data or printed != expected:
            quiet_since = None
        elif quiet_since is None:
            quiet_since = time.time()
        elif time.time() - quiet_since > 0.3:
            break
    printed = got.replace(b"\r\n", b"\n")

    # What went to the display last, in the form of the emulator's runner
    is_frame_right = True
    if frame is not None:
        rows, answer = bridge.must("frame")
        with open(frame) as frame_file:
            wanted = frame_file.read()
        if answer.endswith(" console"):
            # The screen shows the console: the pixels count, and not the number of frames that the
            # programs before have shown, which depends on the speed of the machine
            wanted = wanted.partition("\n")[2]
            shown = "".join(row + "\n" for row in rows)
        else:
            shown = "frames " + answer.split("frames=")[-1] + "\n" + "".join(row + "\n" for row in rows)
        is_frame_right = shown == wanted

    # The port of a program that has locked it shows the lock and no register
    is_lock_right = True
    if with_lock:
        port = numbers_of(bridge.must("regs")[1])
        is_lock_right = port.get("locked") == "1" and "ip" not in port

    _, stat = bridge.must("stat")
    numbers = numbers_of(stat)
    bridge.must("halt")

    if printed == expected and not is_lock_right:
        print(f"FAILED: {name} on the board (the debug port is not locked after the run)")
        return False

    if printed == expected and not is_frame_right:
        print(f"FAILED: {name} on the board (the screen differs from {frame})")
        sys.stdout.write(shown)
        return False

    if printed == expected and numbers["watchdog_resets"] == "0" and numbers["typed_lost"] == "0":
        print(f"passed: {name} on the board ({numbers['requests']} requests, {numbers['recoveries']} broken off, "
              f"{numbers['repeats']} repeated)")
        return True

    if printed != expected and expected.startswith(printed):
        print(f"FAILED: {name} on the board (it has printed {len(printed)} of {len(expected)} bytes in {seconds:g} seconds)")
    else:
        print(f"FAILED: {name} on the board")
        diff = difflib.unified_diff(expected.decode(errors="replace").splitlines(keepends=True),
                                    printed.decode(errors="replace").splitlines(keepends=True),
                                    "expected", "printed")
        sys.stdout.writelines(list(diff)[:40])
    print(stat)
    return False


def check_board(stat, expected, where):
    """Returns the board's number from the monitor's `stat`, which must be `expected` of the file `where`
    when that is given."""
    board = numbers_of(stat).get("board")
    if not board:
        raise BridgeError("The bridge does not tell its board's number, so a step could reach another Pico: "
                          "load the firmware of this repository first")
    if expected is not None and board != expected:
        raise BridgeError(f"The bridge is board {board}, not {expected} of {where}: nothing was done")
    return board


def move_disk(port, direction, image, expected=None, where=None):
    """Writes the file `image` to the disk in the flash of the Pico, or reads the disk into it.

    The monitor tells where the disk is, and picotool does the work. It restarts the Pico into its boot
    loader and back, so the serial port goes away and comes back. With `expected`, the board's number
    that the file `where` holds, the board that answers here must be that one.
    """
    bridge = Bridge(port)
    try:
        _, stat = bridge.must("stat")
    finally:
        bridge.close()
    # picotool is given the number of the board that answered here at every step, so that it works on
    # this Pico and on no other
    board = check_board(stat, expected, where)
    start = int(numbers_of(stat)["disk_flash"], 16)
    if start == 0:
        raise BridgeError("The bridge reports no disk: its disk would lie over its firmware. Build it with fewer DISK_SECS")
    size = int(numbers_of(stat)["disk_size"])
    select = ["--ser", board]
    saved = None
    # the saved disk once picotool has read it to its end and its size is checked
    whole = []

    copy = None
    if direction == "put":
        # picotool opens the image after the restart, so it loads a copy of its own, made and measured
        # here: a build that replaces the image meanwhile changes nothing
        # The copy lies beside the image, in the clone, as the scratch of the clone does, so the image's
        # folder must be one that may be written. An image of another size is refused before a copy, and
        # the copy takes no more than one byte past the disk, so a large file cannot fill the host's disk
        if os.path.getsize(image) != size:
            raise BridgeError(f"The disk has {size} bytes, and {image} has {os.path.getsize(image)}; nothing was done")
        try:
            handle, copy = tempfile.mkstemp(prefix=os.path.basename(image) + ".", suffix=".put",
                                            dir=image_folder(image))
        except OSError as error:
            raise BridgeError(f"No copy of {image} can be made beside it ({error}): put the image in a folder "
                              "that may be written; nothing was done") from None
        try:
            # the copy's file first, so that its descriptor is closed when the image cannot be opened
            with os.fdopen(handle, "wb") as target, open(image, "rb") as source:
                target.write(source.read(size + 1))
            if os.path.getsize(copy) != size:
                raise BridgeError(f"The disk has {size} bytes, and {image} has changed to another size; nothing was done")
        except BaseException:
            os.remove(copy)
            raise
        arguments = ["load", "-v", copy, "-t", "bin", "-o", f"{start:#x}"]
    else:
        refuse_destination(image)
        # the file that is there now, or none, is the one the saved disk may replace at the end
        origin = file_identity(image)
        # into a new file of its own beside it first, so that a save that fails leaves the old file as it was
        handle, saved = tempfile.mkstemp(prefix=os.path.basename(image) + ".", suffix=".part",
                                         dir=image_folder(image))
        os.close(handle)
        arguments = ["save", "-r", f"{start:#x}", f"{start + size:#x}", saved, "-t", "bin"]

    # Three steps: into the boot loader, the work, and back. picotool can do all three in one call (-f),
    # but with the firmware of 2026-11-24 the boot loader then stops answering after the work, for a
    # reason that is not known; in three calls it does not.
    # The second step reads from the Pico itself what its flash holds: the build checks only its own
    # firmware, so a flash with another image that picotool sees, or a partition table, is refused, and
    # the one image there must end below the disk, since a write over it would erase it. picotool sees
    # only images where the boot loader looks, so a raw image, or one at another place, is not refused
    info = ["info"]
    try:
        # A saved disk replaces the file only once the same board answers again, and only if the file is
        # still one that may be replaced; a disk read whole is kept, and named, when the restart after it,
        # the board's return or that check fails
        try:
            picotool_steps(direction, image, arguments, info, select, start, size, saved, whole)
            wait_for_board(port, board)
            if saved is not None:
                refuse_destination(image)
                if file_identity(image) != origin:
                    raise BridgeError(f"{image} has been replaced by another file meanwhile, which the saved disk does not replace")
        except BaseException as error:
            # any failure after a whole read keeps it, an error of the system or a stop by the user too
            if saved is None or not whole:
                raise
            kept, saved = saved, None
            if not isinstance(error, Exception):
                print(f"The disk was read whole and is kept in {kept}; {image} is as it was", file=sys.stderr)
                raise
            raise BridgeError(f"{error}\nThe disk was read whole and is kept in {kept}; {image} is as it was") from None
        if saved is not None:
            # A failed rename, or a failed copy of the file's mode before it, keeps the disk read whole too
            # The saved disk is on the host's disk before it takes the file's place, and the rename is
            # too, before a board target writes the board: a loss of power then keeps one of them, as far
            # as the drive keeps what it reports written (on macOS the drive's own cache is flushed too,
            # with F_FULLFSYNC). The file is checked to be the one that was there at the start, but a file
            # that takes its name between that check and the rename, or a write into the same file meanwhile,
            # is replaced: nothing else may write the image while the disk is read.
            try:
                with open(saved, "rb") as done:
                    sync_to_disk(done.fileno())
                if os.path.exists(image):
                    shutil.copymode(image, saved)
                if os.name == "nt":
                    if not ctypes.windll.kernel32.MoveFileExW(saved, image, 0x9):
                        raise ctypes.WinError()
                else:
                    os.replace(saved, image)
            except BaseException as error:
                # a stop by the user here keeps the read too; a rename that has happened left no read behind
                if not os.path.exists(saved):
                    saved = None
                    raise
                kept, saved = saved, None
                if not isinstance(error, Exception):
                    print(f"The disk was read whole and is kept in {kept}; {image} is as it was", file=sys.stderr)
                    raise
                raise BridgeError(f"{image} could not be replaced: {error}\nThe disk was read whole and is kept in {kept}") from None
            saved = None
            if os.name == "nt":
                return
            try:
                folder = os.open(image_folder(image), os.O_RDONLY)
                try:
                    sync_to_disk(folder)
                finally:
                    os.close(folder)
            except OSError as error:
                raise BridgeError(f"{image} holds the disk, but the rename could not be written to the host's disk: {error}") from None
    finally:
        # A read of the whole size is never removed: a stop by the user at any point after it, between two
        # checks or two handlers too, keeps it, and only a short one goes. Only a read that picotool ended
        # well and whose size was checked is called whole; a file of the size of the disk whose read failed,
        # or was stopped before its check, is kept as not checked, since it may not hold the board's disk
        if saved is not None and os.path.exists(saved):
            if direction == "get" and saved in whole:
                print(f"The disk was read whole and is kept in {saved}; {image} is as it was", file=sys.stderr)
            elif direction == "get" and os.path.getsize(saved) == size:
                print(f"{saved} has the size of the disk and is kept, but its read did not end well or was not "
                      f"checked, so it may not hold the board's disk; {image} is as it was", file=sys.stderr)
            else:
                os.remove(saved)
        if copy is not None and os.path.exists(copy):
            os.remove(copy)


def sync_to_disk(fd):
    """Writes what the host keeps of the file `fd` to its disk; on macOS, where fsync leaves it in the
    drive's own cache, with F_FULLFSYNC, which asks the drive to write its cache too. Where the file system
    does not offer F_FULLFSYNC, fsync does what it can; any other error of F_FULLFSYNC, as of the device,
    is raised."""
    if os.name != "nt" and hasattr(fcntl, "F_FULLFSYNC"):
        try:
            fcntl.fcntl(fd, fcntl.F_FULLFSYNC)
            return
        except OSError as error:
            if error.errno not in (errno.ENOTSUP, errno.EOPNOTSUPP, errno.EINVAL, errno.ENOTTY):
                raise
    os.fsync(fd)


# the errors of subprocess.run that come only before the program runs: no pipe could be made (its wait for
# the output, poll or select, opens no file); EAGAIN and ENOMEM are left out, as the wait can give them too
# after the program has started, and a load that has not started then gets a warning it did not need
NOT_STARTED = (errno.EMFILE, errno.ENFILE)


def image_folder(image):
    """The folder that holds `image`, found as opening it finds it: a link is resolved before the ".." that
    follows it, where abspath would drop "<link>/.." by text and name another folder"""
    return os.path.realpath(os.path.dirname(image) or ".")


def file_identity(path):
    """The device and inode of the file at `path`, not following a link, or None if there is none."""
    try:
        info = os.lstat(path)
    except FileNotFoundError:
        return None
    return (info.st_dev, info.st_ino)


def refuse_destination(image):
    """Refuses a file of `disk get` that a rename must not replace: a rename would put a file where a link
    was, take one name away from a file with several, or replace a file that may not be written."""
    if os.path.lexists(image) and (os.path.islink(image) or not os.path.isfile(image)
                                   or os.stat(image).st_nlink > 1 or not os.access(image, os.W_OK)):
        raise BridgeError(f"{image} is a link, not a plain file, has other names or may not be written: "
                          f"give a plain file or a new name; nothing was done")


def wait_for_board(port, board):
    """Waits until the firmware is back after picotool: its monitor answers, and it is the board `board`."""
    end = time.time() + RESTART_SECONDS
    while time.time() < end:
        time.sleep(0.5)
        if port is None and len(pico_ports()) != 1:
            continue
        # The port may come and go meanwhile: Bridge then fails with either error, and the wait goes on
        try:
            bridge = Bridge(port)
        except (BridgeError, OSError):
            continue
        try:
            _, stat = bridge.must("stat", timeout=1.0)
        except (BridgeError, OSError):
            continue
        finally:
            bridge.close()
        if numbers_of(stat).get("board") != board:
            raise BridgeError(f"Another board answers after picotool, not {board}")
        return
    raise BridgeError("The Pico has not come back after picotool")


def picotool_steps(direction, image, arguments, info, select, start, size, saved, whole=None):
    """Runs the steps of picotool for `move_disk` on the board that `select` names. A step in the boot
    loader that fails restarts the Pico out of it before the error."""
    # A stop by the user or an error of the system once the Pico is sent into its boot loader names the
    # command that restarts it, and a put whose load has begun, stopped or failed, says that part of the
    # disk may have been written
    entered = False
    loading = False
    partly = "\nThe load of the disk had begun, so part of the disk may have been written."
    try:
        enter_loader = ["reboot", "-u"]
        for step in (enter_loader, info, arguments, ["reboot"]):
            entered = True
            is_in_loader = step is info or step is arguments
            # the load of a put writes only while its picotool runs: before it starts nothing is written,
            # and once it ends well the disk is whole
            loading = step is arguments and direction == "put"
            try:
                command = ["picotool"] + step + select
                if step is enter_loader:
                    command.append("-f")  # device selection precedes force in picotool
                result = subprocess.run(command, capture_output=True, text=True,
                                        timeout=PICOTOOL_SECONDS)
            except OSError as error:
                # picotool could not be started when the error names it (its exec failed) or is one that only
                # the start gives: EMFILE or ENFILE when the pipes are made; a step that has not started has
                # written nothing, and a first step that has not started has done nothing; any other OS error
                # (EAGAIN or ENOMEM too) may come once picotool runs, while its output is read, and leaves the
                # step begun
                if getattr(error, "filename", None) == "picotool" or error.errno in NOT_STARTED:
                    loading = False
                    if "-u" in step:
                        entered = False
                raise
            except subprocess.TimeoutExpired:
                # It has happened (once, on 2026-11-26, after dozens of good calls that night) that picotool
                # restarted the Pico into the boot loader and then did not return. The Pico is in the loader
                # then, and the work can go on.
                if "-u" in step:
                    continue
                # In the boot loader the Pico is restarted here, and the hint comes only if that fails; after
                # the work, the step that timed out was the restart itself
                if is_in_loader:
                    note = leave_loader(select) or "; the Pico has been restarted out of its boot loader"
                    note += partly if step is arguments and loading else ""
                    raise BridgeError(f"picotool {step[0]} has not ended in {PICOTOOL_SECONDS} seconds{note}")
                raise BridgeError(f"picotool {step[0]} has not ended in {PICOTOOL_SECONDS} seconds; "
                                  f"`{' '.join(['picotool', 'reboot'] + select)}` restarts the Pico out of its boot loader")
            if result.returncode != 0:
                note = leave_loader(select) if is_in_loader else ""
                note += partly if step is arguments and loading else ""
                if step[0] == "reboot" and "-u" not in step:
                    # the restart after the work: the Pico may be left in its boot loader
                    note = f"\nThe Pico may still be in its boot loader: `{' '.join(['picotool', 'reboot'] + select)}` restarts it."
                elif step[0] == "reboot":
                    # the restart into the boot loader: it may have happened before the error came back
                    note = (f"\nThe Pico may have gone into its boot loader before the error came back: "
                            f"`{' '.join(['picotool', 'reboot'] + select)}` restarts it.")
                raise BridgeError(f"picotool {step[0]} has failed:\n{result.stdout}{result.stderr}{note}")
            loading = False
            if step[0] == "reboot" and "-u" in step:
                time.sleep(LOADER_SECONDS)
            if step is info:
                # picotool prints an image's end only when the image tells it, so on an RP2350 with a partition
                # table an image with no end would pass a check of the ends it prints: the disk is moved only on
                # a Pico whose flash holds one image, with its end, and no partition table, as a heading
                # "Partition N" or a block of the type "partition table" shows it ("last booted partition" is
                # in the boot information of every RP2350); a table with no entries that picotool prints with
                # neither, raw data, and an image at a place no table names, are not seen, and not refused
                ends = [int(end, 16) for end in re.findall(r"binary end:\s+0x([0-9a-fA-F]+)", result.stdout)]
                several = (len(ends) > 1 or result.stdout.count("Program Information") > 1
                           or re.search(r"^\s*Partition\b|partition table", result.stdout,
                                        re.IGNORECASE | re.MULTILINE) is not None)
                if not ends or several or ends[0] > start:
                    note = leave_loader(select)
                    if several:
                        raise BridgeError(f"The flash of the Pico holds more than one image or a partition table, and "
                                          f"picotool does not tell where every image ends: the disk is moved only on a "
                                          f"Pico with the bridge's firmware alone; nothing was done:\n{result.stdout}{note}")
                    if not ends:
                        raise BridgeError(f"picotool info does not tell where the firmware ends:\n{result.stdout}{note}")
                    raise BridgeError(f"The firmware of the Pico ends at {ends[0]:#x}, past the disk at "
                                      f"{start:#x}: the disk would lie over it. Build the firmware with fewer DISK_SECS{note}")
            if step is arguments and direction == "get":
                # A disk kept to be put back must be whole: a missing or short file fails even when picotool
                # ends well
                got = os.path.getsize(saved) if os.path.isfile(saved) else -1
                if got != size:
                    note = leave_loader(select)
                    raise BridgeError(f"picotool has saved {max(got, 0)} bytes of the disk into {saved}, not {size}{note}")
                # The read is whole from here on: a restart that fails after it does not lose it
                if whole is not None:
                    whole.append(saved)
    except BridgeError:
        raise
    except BaseException:
        if entered:
            part = "a stopped `disk put` may have written part of the disk; " if loading else ""
            print(f"The step was stopped: {part}the Pico may still be in its boot loader: "
                  f"`{' '.join(['picotool', 'reboot'] + select)}` restarts it", file=sys.stderr)
        raise


def leave_loader(select):
    """Restarts the Pico that `select` names out of its boot loader, after a step there has failed. Returns
    nothing when it has, otherwise a sentence for the error that says so."""
    command = ["picotool", "reboot"] + select
    try:
        if subprocess.run(command, capture_output=True, text=True, timeout=PICOTOOL_SECONDS).returncode == 0:
            return ""
    except subprocess.TimeoutExpired:
        pass
    return f"\nThe Pico may still be in its boot loader: `{' '.join(command)}` restarts it."


def main():
    parser = argparse.ArgumentParser(description="Runs a program on the board through the bridge.")
    parser.add_argument("--port", help="serial port of the Pico (found by itself if there is one Pico)")
    parser.add_argument("--board-file", help="a file with the board's number, as `board` prints it: every command "
                                             "first checks that the bridge is that board")
    commands = parser.add_subparsers(dest="command", required=True)

    run = commands.add_parser("run", help="load a firmware image and run it")
    run.add_argument("image")
    run.add_argument("--clock", type=int, metavar="N", help="clock of the chip: the system clock of the Pico divided by N")
    run.add_argument("--for", dest="seconds", type=float, metavar="S", help="show the output of S seconds and leave")
    run.add_argument("--type", dest="text", metavar="TEXT", help="with --for: type TEXT to the program")

    save = commands.add_parser("save", help="keep a firmware image in the flash of the Pico, which then runs it at every power-up")
    save.add_argument("image")

    chk = commands.add_parser("check", help="run a firmware image and compare what it prints with a file")
    chk.add_argument("image")
    chk.add_argument("expect")
    chk.add_argument("--clock", type=int, metavar="N", help="clock of the chip: the system clock of the Pico divided by N")
    chk.add_argument("--for", dest="seconds", type=float, default=300.0, metavar="S", help="longest run in seconds (300)")
    chk.add_argument("--input", metavar="FILE", help="type the bytes of FILE to the program")
    chk.add_argument("--steps", metavar="TRACE", help="first run the instructions of the emulator's TRACE one at a time")
    chk.add_argument("--keys", metavar="BYTES", help="send these bytes, given in hex, as a keyboard does")
    chk.add_argument("--frame", metavar="FILE", help="compare what went to the display last with FILE")
    chk.add_argument("--press", metavar="TIMES", help="press the push button at these times, in seconds after the start; "
                          "a time may come with the length of the press in milliseconds, as 12.5:3000")
    chk.add_argument("--regs", action="store_true", help="with --steps: read the debug port of the chip around every step")
    chk.add_argument("--lock", action="store_true", help="the program locks the debug port: open before the run, locked after it")

    commands.add_parser("term", help="be the terminal of the program that runs")
    commands.add_parser("raw", help="switch the console into the raw mode and join it with stdin and stdout")

    cmd = commands.add_parser("cmd", help="give the monitor one line")
    cmd.add_argument("line")

    disk = commands.add_parser("disk", help="write or read the disk in the flash of the Pico")
    disk.add_argument("direction", choices=["put", "get"])
    disk.add_argument("image")
    commands.add_parser("board", help="print the board's number, which `--board-file` checks")

    args = parser.parse_args()

    status = 0
    bridge = None
    try:
        # The board's number is checked on the connection that then does the work, never on another one
        expected = None
        if args.board_file is not None:
            with open(args.board_file) as file:
                expected = file.read().strip()
            if not expected:
                raise BridgeError(f"{args.board_file} holds no board's number: nothing was done")

        if args.command == "disk":
            move_disk(args.port, args.direction, args.image, expected, args.board_file)
            return 0

        bridge = Bridge(args.port)
        if args.command == "board" or expected is not None:
            board = check_board(bridge.must("stat")[1], expected, args.board_file)
            if args.command == "board":
                print(board)
                return 0

        if args.command == "run":
            print(bridge.load(args.image), file=sys.stderr)
            if args.clock is not None:
                print(bridge.must(f"clock {args.clock}")[1], file=sys.stderr)
            bridge.must("run")
            bridge.forget()
            if args.seconds is None:
                terminal(bridge)
            else:
                watch(bridge, args.seconds, args.text.encode().decode("unicode_escape").encode() if args.text else None)
        elif args.command == "check":
            status = 0 if check(bridge, args.image, args.expect, args.seconds, args.clock, args.input, args.steps,
                                args.keys, args.regs, args.frame,
                                [parse_press(at) for at in args.press.split()] if args.press else None,
                                args.lock) else 1
        elif args.command == "save":
            print(bridge.load(args.image), file=sys.stderr)
            print(bridge.must("save", timeout=60.0)[1], file=sys.stderr)
            bridge.must("run")
        elif args.command == "term":
            terminal(bridge)
        elif args.command == "raw":
            # The mode lasts while this port is open, so the same port carries the debugger's bytes;
            # the monitor's "ok raw" stays unprinted, since GDB shows the stderr of the command it runs
            bridge.must("raw")
            relay(bridge)
        else:
            lines, text = bridge.command(args.line)
            for line in lines:
                print(line)
            print(text)
            status = 0 if text.startswith("ok") else 1
    except (BridgeError, OSError) as error:
        print(error, file=sys.stderr)
        status = 1
    finally:
        if bridge is not None:
            bridge.close()

    return status


if __name__ == "__main__":
    sys.exit(main())
