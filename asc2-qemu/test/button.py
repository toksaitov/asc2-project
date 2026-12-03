#!/usr/bin/env python3
# button.py: runs QEMU in normal mode and presses the button of the bridge
# as an events file of `asc_reftrace -e` says, each group of presses timed
# from the line with which its program announces itself:
#
#   button.py EVENTS SOCKET OUTPUT TEXT... -- COMMAND...
#
# COMMAND runs QEMU with `-serial stdio` and with QMP on the Unix socket
# SOCKET (`-qmp unix:SOCKET,server=on,wait=off`); what the console prints is
# copied to OUTPUT. The events of EVENTS fall into groups, which the comment
# lines separate, and the n-th group belongs to the program whose line
# begins with the n-th TEXT. In `asc_reftrace` an event comes at a count of
# retired instructions, and the clock of the bridge gains 8 us with each
# (RP_US_PER_STEP of asc.h), so a hold of 250000 instructions lasts the two
# seconds that end a program of the showcase. In normal mode the clock of
# QEMU keeps the board's time, so here the first event of a group comes when
# the console prints its TEXT at the start of a line, and each other one that
# many microseconds after it. An event sets `button` of `/machine/bridge`
# with QMP's `qom-set`.
#
# The exit status is that of COMMAND, or 1 when the run ended with status 0
# before the console printed every TEXT. A program ends two seconds into a
# hold, so the release that ends the hold may come after the run's end.
#
# SPDX-License-Identifier: GPL-2.0-or-later

import json
import os
import select
import socket
import subprocess
import sys
import time

US_PER_STEP = 8
TIMEOUT = 30


class Failure(Exception):
    pass


def read_groups(path):
    """The groups of EVENTS: lists of (order, is_down), one for each run of
    events between comment lines"""
    groups = [[]]
    with open(path) as f:
        for number, line in enumerate(f, 1):
            line = line.split('#', 1)[0].strip()
            if not line:
                if groups[-1]:
                    groups.append([])
                continue
            order, _, kind = line.partition(',')
            if not order.strip().isdigit() or kind.strip() not in ('down', 'up'):
                raise Failure('Invalid event of the button on line %d of %s: %r' % (number, path, line))
            groups[-1].append((int(order), kind.strip() == 'down'))
    if not groups[-1]:
        groups.pop()
    return groups


def connect(path):
    end = time.monotonic() + TIMEOUT
    while True:
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        try:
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
        if 'event' not in msg:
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


def drive(proc, groups, texts, socket_path, output_path):
    """Copies the console of proc to OUTPUT and presses the button; returns
    the status of the run"""
    sock = connect(socket_path)
    f = sock.makefile('r', encoding='utf-8')
    console = b''
    searched = 0
    found = 0
    due = []
    try:
        if 'QMP' not in read_msg(f):
            raise Failure('QEMU did not greet with QMP')
        qmp(f, sock, 'qmp_capabilities')
        with open(output_path, 'wb') as out:
            while True:
                timeout = None
                if due:
                    timeout = max(0.0, due[0][0] - time.monotonic())
                ready, _, _ = select.select([proc.stdout], [], [], timeout)
                if ready:
                    data = os.read(proc.stdout.fileno(), 4096)
                    if not data:
                        break
                    out.write(data)
                    console += data
                while found < len(texts):
                    line = b'\n' + texts[found].encode()
                    at = console.find(line, searched)
                    if at < 0:
                        searched = max(searched, len(console) - len(line) + 1)
                        break
                    searched = at + len(line)
                    start = time.monotonic()
                    first = groups[found][0][0]
                    due += [(start + (order - first) * US_PER_STEP / 1e6, is_down)
                            for order, is_down in groups[found]]
                    due.sort()
                    found += 1
                while due and due[0][0] <= time.monotonic():
                    qmp(f, sock, 'qom-set', path='/machine/bridge', property='button', value=due[0][1])
                    due.pop(0)
    finally:
        f.close()
        sock.close()
    status = proc.wait()
    if status == 0 and found < len(texts):
        raise Failure('the console did not print %r at the start of a line' % texts[found])
    return status


def main():
    args = sys.argv[1:]
    if '--' not in args or args.index('--') < 4 or args[-1] == '--':
        raise Failure('Usage: button.py EVENTS SOCKET OUTPUT TEXT... -- COMMAND...')
    split = args.index('--')
    events_path, socket_path, output_path = args[:3]
    texts = args[3:split]
    groups = read_groups(events_path)
    if len(groups) != len(texts):
        raise Failure('%s has %d groups of events for %d programs' % (events_path, len(groups), len(texts)))
    proc = subprocess.Popen(args[split + 1:], stdout=subprocess.PIPE)
    try:
        return drive(proc, groups, texts, socket_path, output_path)
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()


if __name__ == '__main__':
    try:
        sys.exit(main())
    except Failure as e:
        print('button.py: %s' % e, file=sys.stderr)
        sys.exit(1)
