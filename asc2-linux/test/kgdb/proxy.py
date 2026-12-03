#!/usr/bin/env python3
#
# proxy.py: boots the kgdb kernel in asc_gdb and puts GDB on its console.
#
# Usage: proxy.py LOG SECONDS GDB_COMMAND... -- ASC_GDB_COMMAND...
#
# The emulator runs with its console on a free port (`-c 0`). Every byte of
# the console goes to LOG. Once kgdb says that it waits, the proxy listens on
# a free port of its own, writes `target remote` for it into the file that
# the GDB command names as `@CONNECT@`, and starts GDB. The bytes of GDB go
# to the console and those of the console to GDB, and to LOG. When GDB has
# ended, the proxy logs on until the console ends in the shell's prompt
# after the line `invalid: ` that `init.sh` prints, then stops the emulator.
# It gives up after SECONDS in all. The status is GDB's, or 1 when the
# console did not end.

import re
import select
import socket
import subprocess
import sys
import time

WAITING = b"Waiting for connection from remote gdb"
LAST = b"invalid: "
PROMPT = b"# "


def ended(text):
    return LAST in text and text.endswith(PROMPT) and \
        text.rfind(LAST) < len(text) - len(PROMPT)


def main():
    args = sys.argv[1:]
    log_path, seconds = args[0], float(args[1])
    split = args.index("--")
    gdb_cmd, emu_cmd = args[2:split], args[split + 1:]
    deadline = time.monotonic() + seconds

    emu = subprocess.Popen(emu_cmd, stderr=subprocess.PIPE)
    status = 1
    try:
        line = emu.stderr.readline().decode()
        m = re.search(r"console on port (\d+)", line)
        if not m:
            print("Failed to start the emulator: " + line.strip(), file=sys.stderr)
            return 1
        con = socket.create_connection(("127.0.0.1", int(m.group(1))))
        status = run(con, log_path, gdb_cmd, deadline)
    finally:
        emu.kill()
        emu.wait()
    return status


def run(con, log_path, gdb_cmd, deadline):
    text = b""
    gdb = listen = peer = None
    gdb_status = None
    with open(log_path, "wb") as log:
        while time.monotonic() < deadline:
            fds = [con] + [s for s in (listen, peer) if s is not None]
            ready, _, _ = select.select(fds, [], [], 1.0)
            if con in ready:
                data = con.recv(4096)
                if not data:
                    break
                log.write(data)
                log.flush()
                if peer is not None:
                    peer.sendall(data)
                text += data
                if gdb is None and gdb_status is None and WAITING in text:
                    listen = socket.socket()
                    listen.bind(("127.0.0.1", 0))
                    listen.listen(1)
                    gdb = start_gdb(gdb_cmd, listen.getsockname()[1])
                if gdb_status is not None and ended(text):
                    return gdb_status
            if listen is not None and listen in ready:
                peer, _ = listen.accept()
                listen.close()
                listen = None
            if peer is not None and peer in ready:
                data = peer.recv(4096)
                if data:
                    con.sendall(data)
                else:
                    peer.close()
                    peer = None
            if gdb is not None and gdb.poll() is not None:
                gdb_status = gdb.returncode
                gdb = None
                if peer is not None:
                    peer.close()
                    peer = None
                if ended(text):
                    return gdb_status
        print("FAILED: the console did not end in time", file=sys.stderr)
        if gdb is not None:
            gdb.kill()
            gdb.wait()
        return 1


def start_gdb(gdb_cmd, port):
    cmd = []
    for arg in gdb_cmd:
        if arg.startswith("@CONNECT@"):
            path = arg[len("@CONNECT@"):]
            with open(path, "w") as f:
                f.write("target remote 127.0.0.1:%d\n" % port)
            arg = path
        cmd.append(arg)
    return subprocess.Popen(cmd)


if __name__ == "__main__":
    sys.exit(main())
