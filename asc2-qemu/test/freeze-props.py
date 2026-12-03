#!/usr/bin/env python3
# freeze-props.py: checks through QMP that the `until` and `prompt` QOM
# properties of `/machine` cannot be changed after startup.
#
# Usage: freeze-props.py SOCKET UNTIL PROMPT
#
# UNTIL and PROMPT are the values set on the command line (or empty when
# unset). The script attempts to overwrite each with a shorter string and
# with an empty string (or a non-empty string when unset), verifies that
# every `qom-set` returns an error, checks `qom-get` retains the original
# value, and exits QEMU with `quit`.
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
    return read_msg(f)


def check_prop(f, sock, name, orig, tries):
    for value in tries:
        res = qmp(f, sock, 'qom-set', path='/machine', property=name, value=value)
        if 'error' not in res:
            raise Failure('qom-set /machine %s=%r succeeded: %r' % (name, value, res))
    res = qmp(f, sock, 'qom-get', path='/machine', property=name)
    if 'return' not in res:
        raise Failure('qom-get /machine %s failed: %r' % (name, res))
    if res['return'] != orig:
        raise Failure('qom-get /machine %s returned %r, expected %r' %
                      (name, res['return'], orig))


def main():
    if len(sys.argv) != 4:
        raise Failure('Usage: freeze-props.py SOCKET UNTIL PROMPT')
    sock = connect(sys.argv[1])
    f = sock.makefile('r', encoding='utf-8')
    try:
        greeting = read_msg(f)
        if 'QMP' not in greeting:
            raise Failure('unexpected QMP greeting: %r' % greeting)
        res = qmp(f, sock, 'qmp_capabilities')
        if 'return' not in res:
            raise Failure('qmp_capabilities failed: %r' % res)

        until_val = sys.argv[2]
        prompt_val = sys.argv[3]
        until_tries = ['hi', ''] if until_val else ['ok']
        prompt_tries = ['x', ''] if prompt_val else ['$ ']
        check_prop(f, sock, 'until', until_val, until_tries)
        check_prop(f, sock, 'prompt', prompt_val, prompt_tries)
        qmp(f, sock, 'quit')
    finally:
        f.close()
        sock.close()


if __name__ == '__main__':
    try:
        main()
    except (Failure, OSError, ValueError) as e:
        print('freeze-props.py: %s' % e, file=sys.stderr)
        sys.exit(1)
