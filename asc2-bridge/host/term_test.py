#!/usr/bin/env python3
"""Checks that `bridge.py term` shows what the bridge sent as the port opened.

The bridge prints the failure of its test of the wires when the host opens the
port. Here a pseudo-terminal stands for the port, and that line waits in its
input before bridge.py opens it. A second pseudo-terminal is the keyboard of
`term`. Once `term` has set the keyboard raw, the port is open and set up, and
the bridge's side sends a last line; `term` must show the first line before it.
Ctrl-] on the keyboard then ends `term`.

    term_test.py BRIDGE_PY
"""

import os
import select
import subprocess
import sys
import termios
import time
import tty

AT_OPEN = b"bridge: the test of the wires has failed, and the chip stays in reset: D3 reads 0 with the pull-up: something holds it low\r\n"
AFTER = b"bridge: a line after the port was set up\r\n"
LEAVE_KEY = b"\x1d" # Ctrl-]
SECONDS = 10        # the longest wait for each step; a step takes milliseconds


def is_raw(fd):
    return not termios.tcgetattr(fd)[3] & termios.ICANON


def check(bridge_py):
    pico, port = os.openpty()     # the bridge's end and the host's end of the port
    keys, keyboard = os.openpty() # the test's end and term's end of the keyboard
    tty.setraw(port)              # so that the line waits unchanged and is not echoed
    os.write(pico, AT_OPEN)
    proc = subprocess.Popen([sys.executable, "-I", bridge_py, "--port", os.ttyname(port), "term"],
                            stdin=keyboard, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try:
        end = time.time() + SECONDS
        while not is_raw(keyboard):
            if proc.poll() is not None or time.time() > end:
                return "term did not start: " + proc.stdout.read().decode(errors="replace")
            time.sleep(0.01)
        os.write(pico, AFTER)
        shown = b""
        end = time.time() + SECONDS
        while AFTER not in shown:
            if time.time() > end:
                return f"term showed {shown!r} and not the line sent after the port was set up"
            if select.select([proc.stdout], [], [], 0.1)[0]:
                data = os.read(proc.stdout.fileno(), 4096)
                if not data:
                    return f"term ended after showing {shown!r}"
                shown += data
        os.write(keys, LEAVE_KEY)
        proc.wait(timeout=SECONDS)
        if AT_OPEN not in shown.split(AFTER)[0]:
            return f"term lost the line sent as the port opened: it showed {shown!r}"
        return None
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        proc.stdout.close()
        for fd in (pico, port, keys, keyboard):
            os.close(fd)


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: term_test.py BRIDGE_PY")
    failure = check(sys.argv[1])
    if failure:
        print(f"term_test: FAIL: {failure}")
        sys.exit(1)
    print("term_test: the line sent as the port opened reached term")


if __name__ == "__main__":
    main()
