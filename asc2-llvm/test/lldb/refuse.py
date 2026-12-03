#!/usr/bin/env python3
# refuse.py: a proxy between LLDB and asc_gdb that refuses the read of r1,
# for the session of session.sh that checks a result LLDB cannot read.
#
# Usage: python3 -I refuse.py PORT
#
# It listens on a free TCP port of 127.0.0.1, writes "Listening on port N"
# and serves one client, which it connects to asc_gdb on PORT. It passes the
# bytes on both ways, but answers the client's packet `p1`, the read of
# register r1, with the error E00 itself. The client's acknowledgement of
# that answer goes on to asc_gdb, which drops a '+' that it does not wait
# for. It exits when either side closes, or after TIMEOUT seconds of
# silence.

import select
import socket
import sys

TIMEOUT = 120 # seconds; guards against a hang only

REFUSAL = b'+$E00#a5'


# packets(data): split the client's bytes into whole packets and the bytes
# between them, and return those with what is left of an unfinished packet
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


def refused(piece):
    payload = piece[1:piece.find(b'#')] if piece[:1] == b'$' else b''
    return payload == b'p1' or payload.startswith(b'p1;')


def main():
    if len(sys.argv) != 2:
        sys.stderr.write('Usage: refuse.py PORT\n')
        return 1
    listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    listener.bind(('127.0.0.1', 0))
    listener.listen(1)
    print('Listening on port %d' % listener.getsockname()[1], flush=True)
    listener.settimeout(TIMEOUT)
    client, _ = listener.accept()
    listener.close()
    server = socket.create_connection(('127.0.0.1', int(sys.argv[1])),
                                      timeout=TIMEOUT)
    left = b''
    while True:
        ready, _, _ = select.select([client, server], [], [], TIMEOUT)
        if not ready:
            sys.stderr.write('Failed to see a byte in %d seconds\n' % TIMEOUT)
            return 1
        if server in ready:
            data = server.recv(4096)
            if not data:
                return 0
            client.sendall(data)
        if client in ready:
            data = client.recv(4096)
            if not data:
                return 0
            pieces, left = packets(left + data)
            for piece in pieces:
                if refused(piece):
                    client.sendall(REFUSAL)
                else:
                    server.sendall(piece)


if __name__ == '__main__':
    sys.exit(main())
