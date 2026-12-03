#!/usr/bin/env python3
# last-step.py: checks lockstep state visible to a stopped debugger at the
# final retirement over GDB's remote serial protocol:
#
#   last-step.py button SOCKET
#       continues to a parking hlt with a button-down event due on it and
#       checks that `/machine/bridge` reports `button` as true.
#
#   last-step.py until-irq SOCKET
#       continues to `until=ok` where the timer expires on the last byte
#       and checks `ip == r4` (`on_timer`), `cr1 == r5` (`_after_until`),
#       `cr5 == 8`, I clear in `flags` and T set in `cr0`.
#
#   last-step.py bound-irq SOCKET
#       continues to the bound of `max-retired` on the same store, with
#       `until` unset, makes the checks of until-irq and detaches, so the
#       run ends with the bound's status.
#
# SPDX-License-Identifier: GPL-2.0-or-later

import socket
import struct
import sys
import time

TIMEOUT = 30

REG_R0 = 0
REG_R4 = 4
REG_R5 = 5
REG_IP = 11
REG_FLAGS = 12
REG_CR0 = 16
REG_CR1 = 17
REG_CR5 = 21

FLAG_I = 0x10
CTRL_T = 0x08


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


def send(sock, data):
    checksum = sum(data.encode()) & 0xff
    sock.sendall(('$%s#%02x' % (data, checksum)).encode())


def receive(sock):
    buf = b''
    while True:
        byte = sock.recv(1)
        if not byte:
            raise Failure('The server closed the connection')
        if not buf and byte != b'$':
            continue
        buf += byte
        if len(buf) >= 3 and buf[-3:-2] == b'#':
            sock.sendall(b'+')
            return buf[1:-3].decode()


def command(sock, data):
    send(sock, data)
    return receive(sock)


def get_reg(sock, n):
    reply = command(sock, 'p%x' % n)
    if len(reply) != 8 or reply.startswith('E'):
        raise Failure('p%x: got %r' % (n, reply))
    return struct.unpack('<I', bytes.fromhex(reply))[0]


def monitor(sock, line):
    reply = command(sock, 'qRcmd,' + line.encode().hex())
    text = ''
    while reply.startswith('O') and reply != 'OK':
        text += bytes.fromhex(reply[1:]).decode()
        reply = receive(sock)
    if reply != 'OK':
        raise Failure('qRcmd %s: got %r' % (line, reply))
    return text


def run_to_stop(sock, what):
    reply = command(sock, 'c')
    if not reply.startswith('T05'):
        raise Failure('%s: c gave %r, not a T05 stop' % (what, reply))


def check_button(sock):
    run_to_stop(sock, 'button')
    r0 = get_reg(sock, REG_R0)
    if r0 != 0x600d:
        raise Failure('button: r0 is 0x%08x, expected 0x0000600d' % r0)
    out = monitor(sock, 'qom-get /machine/bridge button').strip()
    if out != 'true':
        raise Failure('button: qom-get /machine/bridge button gave %r, expected true' % out)


def detach(sock):
    # The machine resumes, and so exits, once receive() has acknowledged its
    # OK; all it sends up to the close is read.
    reply = command(sock, 'D')
    if reply != 'OK':
        raise Failure('D: got %r, not OK' % reply)
    data = b''
    try:
        chunk = sock.recv(64)
        while chunk:
            data += chunk
            chunk = sock.recv(64)
    except socket.timeout:
        raise Failure('D: the machine did not exit after its OK, and sent %r'
                      % data)


def check_until_irq(sock, mode):
    run_to_stop(sock, mode)
    want_ip = get_reg(sock, REG_R4)
    want_cr1 = get_reg(sock, REG_R5)
    got_ip = get_reg(sock, REG_IP)
    got_cr1 = get_reg(sock, REG_CR1)
    got_cr5 = get_reg(sock, REG_CR5)
    got_flags = get_reg(sock, REG_FLAGS)
    got_cr0 = get_reg(sock, REG_CR0)
    if got_ip != want_ip:
        raise Failure('%s: ip is 0x%08x, expected 0x%08x' %
                      (mode, got_ip, want_ip))
    if got_cr1 != want_cr1:
        raise Failure('%s: cr1 is 0x%08x, expected 0x%08x' %
                      (mode, got_cr1, want_cr1))
    if got_cr5 != 8:
        raise Failure('%s: cr5 is 0x%08x, expected 0x00000008' %
                      (mode, got_cr5))
    if got_flags & FLAG_I:
        raise Failure('%s: I flag still set (flags 0x%02x)' %
                      (mode, got_flags))
    if not (got_cr0 & CTRL_T):
        raise Failure('%s: T bit not set in cr0 (cr0 0x%02x)' %
                      (mode, got_cr0))


def main():
    if (len(sys.argv) != 3 or
            sys.argv[1] not in ('button', 'until-irq', 'bound-irq')):
        raise Failure('Usage: last-step.py button|until-irq|bound-irq SOCKET')
    mode = sys.argv[1]
    sock = connect(sys.argv[2])
    try:
        if mode == 'button':
            check_button(sock)
            send(sock, 'k')
        elif mode == 'until-irq':
            check_until_irq(sock, mode)
            send(sock, 'k')
        else:
            check_until_irq(sock, mode)
            detach(sock)
    finally:
        sock.close()


if __name__ == '__main__':
    try:
        main()
    except (Failure, OSError, ValueError) as e:
        print('last-step.py: %s' % e, file=sys.stderr)
        sys.exit(1)
