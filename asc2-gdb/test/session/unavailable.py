#!/usr/bin/env python3
# unavailable.py: a proxy between GDB and asc_gdb that reports r1
# unavailable, for the session of session.sh that checks a result whose
# high word GDB cannot read.
#
# Usage: python3 -I unavailable.py SERVER ARGUMENTS...
#
# GDB starts it through a pipe, `target remote | python3 -I unavailable.py
# ...`, and it starts the server with the arguments on a pipe of its own.
# It passes the bytes on both ways, but writes the digits of r1 in the
# reply to `g` as `xxxxxxxx`, the protocol's mark of a register that the
# server cannot read, and answers the read of r1 by `p1` with that mark
# itself; the client's acknowledgement of that answer goes on to asc_gdb,
# which drops a '+' that it does not wait for. It exits with the server's
# status when either side closes, or after TIMEOUT seconds of silence.
#
# SPDX-License-Identifier: GPL-3.0-or-later

import os
import select
import subprocess
import sys

TIMEOUT = 120 # seconds; guards against a hang only

# The digits of r1 in the reply to `g`: the second register of 4 bytes
R1_DIGITS = slice(8, 16)
MARK = b'xxxxxxxx'


# frame(payload): the packet of a payload, with its checksum
def frame(payload):
    return b'$%s#%02x' % (payload, sum(payload) % 256)


# packets(data): split bytes into whole packets and the bytes between
# them, and return those with what is left of an unfinished packet
def packets(data):
    pieces = []
    while data:
        if data[:1] != b'$':
            end = data.find(b'$')
            if end < 0:
                end = len(data)
            pieces.append(data[:end])
            data = data[end:]
            continue
        end = data.find(b'#')
        if end < 0 or len(data) < end + 3:
            break
        pieces.append(data[:end + 3])
        data = data[end + 3:]
    return pieces, data


def payload(piece):
    return piece[1:piece.find(b'#')] if piece[:1] == b'$' else None


def main():
    if len(sys.argv) < 2:
        sys.stderr.write('Usage: unavailable.py SERVER ARGUMENTS...\n')
        return 1
    server = subprocess.Popen(sys.argv[1:], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE)
    client_in = sys.stdin.fileno()
    client_out = sys.stdout.fileno()
    server_in = server.stdin.fileno()
    server_out = server.stdout.fileno()
    from_client = b''
    from_server = b''
    asked_g = False
    while True:
        ready, _, _ = select.select([client_in, server_out], [], [], TIMEOUT)
        if not ready:
            sys.stderr.write('Failed to see a byte in %d seconds\n' % TIMEOUT)
            server.kill()
            server.wait()
            return 1
        if server_out in ready:
            data = os.read(server_out, 4096)
            if not data:
                break
            pieces, from_server = packets(from_server + data)
            for piece in pieces:
                body = payload(piece)
                if body is not None and asked_g:
                    asked_g = False
                    if len(body) >= R1_DIGITS.stop:
                        body = bytearray(body)
                        body[R1_DIGITS] = MARK
                        piece = frame(bytes(body))
                os.write(client_out, piece)
        if client_in in ready:
            data = os.read(client_in, 4096)
            if not data:
                break
            pieces, from_client = packets(from_client + data)
            for piece in pieces:
                body = payload(piece)
                if body == b'p1':
                    os.write(client_out, b'+' + frame(MARK))
                    continue
                if body == b'g':
                    asked_g = True
                os.write(server_in, piece)
    server.stdin.close()
    try:
        return server.wait(timeout=TIMEOUT)
    except subprocess.TimeoutExpired:
        server.kill()
        server.wait()
        return 1


if __name__ == '__main__':
    sys.exit(main())
