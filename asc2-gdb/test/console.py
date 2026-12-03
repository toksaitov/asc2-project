#!/usr/bin/env python3
#
# console.py: boots Rach2 with its debug server and puts a debugger on its
# console.
#
# Usage: console.py LOG SECONDS DEBUGGER_COMMAND... -- SERVER_COMMAND...
#
# The server is asc_gdb with the console on a free port (`-c 0`), which it
# names on stderr, or QEMU, whose command names the console's port as
# `@PORT@`: the proxy listens there first, and QEMU connects to it. Every
# byte of the console goes to LOG. Once the kernel says that it waits for a
# debugger, the proxy listens on a free port of its own, writes `target
# remote` for it into the file that the debugger's command names as
# `@CONNECT@`, and starts the debugger. The bytes of the debugger go to the
# console and those of the console to the debugger, and to LOG.
#
# The first prompt of the shell that comes in packets, while the debugger
# holds the console, is followed by one Ctrl-C a second later, as a person
# at the debugger would press it. When the debugger has ended, the proxy
# types `exit` at the shell and logs on until the kernel says goodbye, then
# stops the server. It gives up after SECONDS in all. The status is the
# debugger's, or 1 when the console did not end.

import re
import select
import socket
import subprocess
import sys
import time

WAITING = b"Waiting for a debugger on the console"
PROMPT = re.compile(rb"\$O24#[0-9a-f]{2}\$O20#[0-9a-f]{2}")
GOODBYE = b"Reset it to restart."
BREAK_DELAY = 1.0


def main():
    args = sys.argv[1:]
    log_path, seconds = args[0], float(args[1])
    split = args.index("--")
    debugger_cmd, server_cmd = args[2:split], args[split + 1:]
    deadline = time.monotonic() + seconds

    if any("@PORT@" in arg for arg in server_cmd):
        listen = socket.socket()
        listen.bind(("127.0.0.1", 0))
        listen.listen(1)
        port = str(listen.getsockname()[1])
        server = subprocess.Popen([arg.replace("@PORT@", port) for arg in server_cmd],
                                  stdin=subprocess.DEVNULL)
    else:
        listen = None
        server = subprocess.Popen(server_cmd, stdin=subprocess.DEVNULL,
                                  stderr=subprocess.PIPE)
    status = 1
    try:
        if listen is not None:
            listen.settimeout(max(deadline - time.monotonic(), 1))
            con, _ = listen.accept()
            listen.close()
        else:
            line = server.stderr.readline().decode()
            m = re.search(r"console on port (\d+)", line)
            if not m:
                print("Failed to start the server: " + line.strip(), file=sys.stderr)
                return 1
            con = socket.create_connection(("127.0.0.1", int(m.group(1))))
        status = run(con, log_path, debugger_cmd, deadline)
    finally:
        server.kill()
        server.wait()
    return status


def run(con, log_path, debugger_cmd, deadline):
    text = b""
    debugger = listen = peer = None
    debugger_status = None
    break_at = None
    with open(log_path, "wb") as log:
        while time.monotonic() < deadline:
            fds = [con] + [s for s in (listen, peer) if s is not None]
            ready, _, _ = select.select(fds, [], [], 0.1)
            if con in ready:
                data = con.recv(4096)
                if not data:
                    break
                log.write(data)
                log.flush()
                if peer is not None:
                    peer.sendall(data)
                text += data
                if debugger is None and debugger_status is None and WAITING in text:
                    listen = socket.socket()
                    listen.bind(("127.0.0.1", 0))
                    listen.listen(1)
                    debugger = start(debugger_cmd, listen.getsockname()[1])
                if break_at is None and PROMPT.search(text):
                    break_at = time.monotonic() + BREAK_DELAY
                if debugger_status is not None and GOODBYE in text:
                    return debugger_status
            if break_at is not None and break_at <= time.monotonic():
                con.sendall(b"\x03")
                break_at = float("inf")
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
            if debugger is not None and debugger.poll() is not None:
                debugger_status = debugger.returncode
                debugger = None
                break_at = float("inf")
                if peer is not None:
                    peer.close()
                    peer = None
                con.sendall(b"exit\n")
        print("FAILED: the console did not end in the kernel's goodbye", file=sys.stderr)
        if debugger is not None:
            debugger.kill()
            debugger.wait()
        return 1


def start(debugger_cmd, port):
    cmd = []
    for arg in debugger_cmd:
        if arg.startswith("@CONNECT@"):
            path = arg[len("@CONNECT@"):]
            with open(path, "w") as f:
                f.write("target remote 127.0.0.1:%d\n" % port)
            arg = path
        cmd.append(arg)
    return subprocess.Popen(cmd)


if __name__ == "__main__":
    sys.exit(main())
