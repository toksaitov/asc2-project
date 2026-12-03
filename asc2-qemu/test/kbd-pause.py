#!/usr/bin/env python3
# kbd-pause.py: starts QEMU via QMP `cont` and injects a Pause press, a
# Pause release, and an `a` press through QEMU's input layer via
# `input-send-event`.
#
# Usage: kbd-pause.py SOCKET
#
# SPDX-License-Identifier: GPL-2.0-or-later

import json
import socket
import sys
import time

TIMEOUT = 30


class Failure(Exception):
    pass


def connect(path):
    end = time.monotonic() + TIMEOUT
    while True:
        try:
            sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            sock.settimeout(TIMEOUT)
            sock.connect(path)
            return sock
        except OSError:
            sock.close()
            if time.monotonic() > end:
                raise Failure('Failed to connect to %s' % path)
            time.sleep(0.1)


def read_msg(f):
    while True:
        line = f.readline()
        if not line:
            raise Failure('QMP closed the connection')
        msg = json.loads(line)
        if 'event' in msg:
            continue
        return msg


def qmp(f, sock, cmd, **args):
    req = {'execute': cmd}
    if args:
        req['arguments'] = args
    sock.sendall((json.dumps(req) + '\n').encode())
    res = read_msg(f)
    if 'error' in res:
        raise Failure('%s failed: %r' % (cmd, res))
    return res


def main():
    if len(sys.argv) != 2:
        raise Failure('Usage: kbd-pause.py SOCKET')
    sock = connect(sys.argv[1])
    f = sock.makefile('r', encoding='utf-8')
    try:
        greeting = read_msg(f)
        if 'QMP' not in greeting:
            raise Failure('unexpected QMP greeting: %r' % greeting)
        qmp(f, sock, 'qmp_capabilities')
        qmp(f, sock, 'cont')
        qmp(f, sock, 'input-send-event', events=[
            {'type': 'key', 'data': {'down': True, 'key': {'type': 'qcode', 'data': 'pause'}}},
            {'type': 'key', 'data': {'down': False, 'key': {'type': 'qcode', 'data': 'pause'}}},
            {'type': 'key', 'data': {'down': True, 'key': {'type': 'qcode', 'data': 'a'}}},
        ])
    finally:
        f.close()
        sock.close()


if __name__ == '__main__':
    try:
        main()
    except (Failure, OSError, ValueError) as e:
        print('kbd-pause.py: %s' % e, file=sys.stderr)
        sys.exit(1)
