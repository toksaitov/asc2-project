#!/usr/bin/env python3
# debug.py: checks the debug interface of `qemu-system-alm -M asc2` over
# GDB's remote serial protocol on the socket of `-gdb`, with no GDB.
#
# Usage: debug.py SOCKET PARK CONSOLE
#        debug.py -r SOCKET
#
# The machine holds load.s stopped with -S in 8 MB of RAM, which end where
# the boot ROM begins: its data are "ABCD" at 0x00001000 and ip is
# 0x80800000. PARK is the address of its hlt, and CONSOLE the file of the
# console's output. The check
#
#   * reads target.xml (architecture alm, three features) and the 52 bytes
#     of `g`;
#   * writes a distinct value to every register of the description with P
#     and reads it back with p and g, and sees the rows of the dot-product
#     unit in `info registers`; the numbers between the features take no
#     write, nor do cr7, whose write would load the TLB, and cr8, whose
#     write of the key would lock the debug port; sp is ksp or usp as U
#     says;
#   * writes and reads the last word of the high page, at physical
#     0xfffff3fc, and sees the next one, 0xfffff400, refused;
#   * in physical mode and through the kernel window, sees a write of the
#     first word of the boot ROM refused and the word unchanged, as a
#     store there is a bus error, and a write from the last two bytes of
#     RAM into the ROM refused whole, with the bytes of RAM unchanged;
#   * with the byte Z of the console's input waiting, reads and writes the
#     console's data at physical 0xff0014, and reads it with the monitor's
#     xp, and sees each refused, since a debugger never reads a device,
#     and the console's output empty; the program then reads the byte;
#   * writes the data, free RAM and ip, resets the machine through the
#     monitor (qRcmd) and reads them back;
#   * continues to the park, where the machine stops for the debugger at
#     the end of the run, and reads ip, r0 and r4, the console's byte;
#   * writes back cr3 unchanged, which keeps the TLB entry of load.s, and
#     changed, which empties the TLB;
#   * resets the machine and runs it to the park again, and continues
#     once more, which stops at the park again;
#   * resets the machine, runs the hlt alone with 0x5a in r0, which ends
#     the run with the failure status 1, and detaches, after which the
#     machine exits with that status for machine.sh to see.
#
# QEMU answers OK to every P; a write it refuses changes nothing.
#
# With -r it continues an image that the machine holds stopped with -S to
# the end of its run, where the machine stops for the debugger, prints the
# registers r0 to cr5 that it reads there as the columns of a row of the
# trace (`trace_print_row` of asc2-tools/reftrace/trace_common.h), and
# detaches, after which the machine exits with the run's status.
#
# SPDX-License-Identifier: GPL-2.0-or-later

import os
import socket
import struct
import sys
import time

TIMEOUT = 30 # seconds; guards against a hang only

REG_R0 = 0
REG_R4 = 4
REG_FP = 8
REG_SP = 9
REG_LR = 10
REG_IP = 11
REG_FLAGS = 12
REG_CR0 = 16
REG_CR1 = 17
REG_CR2 = 18
REG_CR3 = 19
REG_CR4 = 20
REG_CR5 = 21
REG_CR6 = 22 # usp
REG_CR7 = 23
REG_CR8 = 24
REG_KSP = 25

FLAG_U = 0x20

# A distinct value for each register that takes a write, within the bits
# that it stores: the flags and cr0 6 bits, cr3 a page, cr4 the flags, cr5
# the cause bits. sp is checked apart, as ksp and usp.
VALUES = {
    0: 0x5a000000, 1: 0x5a010101, 2: 0x5a020202, 3: 0x5a030303,
    4: 0x5a040404, 5: 0x5a050505, 6: 0x5a060606, 7: 0x5a070707,
    8: 0x5a080808, 10: 0x5a0a0a0a, 11: 0x5a0b0b0b, REG_FLAGS: 0x0d,
    16: 0x34, 17: 0x5a111111, 18: 0x5a121212, REG_CR3: 0x5a013000,
    20: 0x2a, 21: 0x05123456, REG_CR6: 0x5a161616, REG_KSP: 0x5a191919,
    32: 0x5a202020, 33: 0x5a212121, 34: 0x5a222222,
    36: 0x5a242424, 37: 0x5a252525, 38: 0x5a262626,
}

# The numbers that the description leaves out.
HOLES = [13, 14, 15] + list(range(26, 32)) + [35, 39]

# The rows of the dot-product unit, w and x, as `info registers` prints them.
DOT_ROWS = [(32, 36), (33, 37), (34, 38)]

# The value of cr8 that locks the debug port, "LOCK".
DBG_KEY = 0x4c4f434b

# The boot ROM, which begins where the 8 MB of RAM end, and the kernel window,
# through which the CPU sees it at 0x80800000.
ROM_BASE = 0x00800000
KERNEL_BASE = 0x80000000

# The console's data register of the bridge, and the byte of the input that
# machine.sh gives the console, Z.
CON_DATA = 0x00ff0014
CON_BYTE = 0x5a

# The registers of a row of the trace, r0 to cr5, with the formats of its
# columns: the flags and cr4 in two digits at least, cr0 with no leading
# zero.
ROW = [(n, '%08x') for n in range(8)] + [
    (REG_FP, '%08x'), (REG_KSP, '%08x'), (REG_CR6, '%08x'), (REG_LR, '%08x'),
    (REG_IP, '%08x'), (REG_FLAGS, '%02x'), (REG_CR0, '%x'), (REG_CR1, '%08x'),
    (REG_CR2, '%08x'), (REG_CR3, '%08x'), (REG_CR4, '%02x'), (REG_CR5, '%08x'),
]


class Failure(Exception):
    pass


def connect(path):
    # QEMU makes the socket a moment after it starts.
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
    # A packet is $DATA#CS; the acknowledgements `+` before it are skipped.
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


def expect_error(sock, packet):
    reply = command(sock, packet)
    if not reply.startswith('E'):
        raise Failure('%s: got %r, expected an error' % (packet, reply))


def expect(what, got, want):
    if got != want:
        raise Failure('%s: got %r, expected %r' % (what, got, want))


def hex32(value):
    # A register or a word, as the protocol has it: little-endian hex.
    return struct.pack('<I', value).hex()


def set_reg(sock, n, value):
    expect('P%x' % n, command(sock, 'P%x=%s' % (n, hex32(value))), 'OK')


def get_reg(sock, n):
    reply = command(sock, 'p%x' % n)
    if len(reply) != 8 or reply.startswith('E'):
        raise Failure('p%x: got %r' % (n, reply))
    return struct.unpack('<I', bytes.fromhex(reply))[0]


def expect_reg(sock, what, n, want):
    got = get_reg(sock, n)
    if got != want:
        raise Failure('%s: got 0x%08x, expected 0x%08x' % (what, got, want))


def monitor(sock, line):
    # The monitor's own output comes as O packets before its OK.
    reply = command(sock, 'qRcmd,' + line.encode().hex())
    text = ''
    while reply.startswith('O') and reply != 'OK':
        text += bytes.fromhex(reply[1:]).decode()
        reply = receive(sock)
    expect('qRcmd %s' % line, reply, 'OK')
    return text


def read_target_xml(sock):
    reply = command(sock, 'qXfer:features:read:target.xml:0,ffff')
    if reply[:1] not in ('l', 'm'):
        raise Failure('qXfer target.xml: got %r' % reply)
    return reply[1:]


def run_to_park(sock, park, what, code=0x600d):
    reply = command(sock, 'c')
    if not reply.startswith('T05'):
        raise Failure('%s: c gave %r, not a T05 stop' % (what, reply))
    expect_reg(sock, '%s: ip' % what, REG_IP, park)
    expect_reg(sock, '%s: r0' % what, REG_R0, code)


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


def tlb(sock):
    # The lines of the TLB in `info registers`, from its title to the
    # internal data.
    text = monitor(sock, 'info registers')
    start = text.find('Translation Lookaside Buffer:')
    end = text.find('Internal Data:')
    if start < 0 or end < start:
        raise Failure('info registers has no TLB: %r' % text)
    return text[start:end]


def check_registers(sock):
    for n, value in VALUES.items():
        set_reg(sock, n, value)
    for n, value in VALUES.items():
        expect_reg(sock, 'register %d' % n, n, value)
    core = [VALUES[n] for n in range(REG_SP)] + [VALUES[REG_KSP]] + \
           [VALUES[n] for n in range(REG_SP + 1, REG_FLAGS + 1)]
    expect('g', command(sock, 'g'), ''.join(hex32(v) for v in core))

    for n in HOLES:
        reply = command(sock, 'p%x' % n)
        if not reply.startswith('E'):
            raise Failure('p%x of a hole: got %r' % (n, reply))
        set_reg(sock, n, 0x5aa5a55a)
        reply = command(sock, 'p%x' % n)
        if not reply.startswith('E'):
            raise Failure('p%x of a hole after P: got %r' % (n, reply))

    # info registers prints the rows from the CPU's state, so it sees a
    # register that p and P both take for another.
    text = monitor(sock, 'info registers')
    for i, (w, x) in enumerate(DOT_ROWS):
        line = '  w%d: 0x%08x  x%d: 0x%08x' % (i, VALUES[w], i, VALUES[x])
        if line not in text.splitlines():
            raise Failure('info registers does not show %r' % line)

    # cr2 holds a page of the lower half, for which a write of cr7 that
    # was taken would load an entry.
    if VALUES[REG_CR2] >= 0x80000000:
        raise Failure('cr2 0x%08x is not in the lower half' % VALUES[REG_CR2])
    before = tlb(sock)
    set_reg(sock, REG_CR7, 0x00005003)
    expect_reg(sock, 'cr7 after P', REG_CR7, 0)
    expect('the TLB after P cr7', tlb(sock), before)
    set_reg(sock, REG_CR8, DBG_KEY)
    expect_reg(sock, 'cr8 after P of the key', REG_CR8, 0)
    if '  cr8: 0 (debug lock)' not in monitor(sock, 'info registers'):
        raise Failure('P of the key to cr8 locked the debug port')

    # sp is ksp in kernel mode and usp in user mode.
    set_reg(sock, REG_SP, 0x5a090909)
    expect_reg(sock, 'ksp after P sp', REG_KSP, 0x5a090909)
    expect_reg(sock, 'usp after P sp', REG_CR6, VALUES[REG_CR6])
    set_reg(sock, REG_FLAGS, VALUES[REG_FLAGS] | FLAG_U)
    expect_reg(sock, 'sp in user mode', REG_SP, VALUES[REG_CR6])
    set_reg(sock, REG_SP, 0x5a161717)
    expect_reg(sock, 'usp after P sp', REG_CR6, 0x5a161717)
    expect_reg(sock, 'ksp after P sp', REG_KSP, 0x5a090909)
    set_reg(sock, REG_FLAGS, VALUES[REG_FLAGS])
    expect_reg(sock, 'sp in kernel mode', REG_SP, 0x5a090909)


def check_high_page(sock):
    expect('PhyMemMode on', command(sock, 'Qqemu.PhyMemMode:1'), 'OK')
    expect('M fffff3fc', command(sock, 'Mfffff3fc,4:c33c5aa5'), 'OK')
    expect('m fffff3fc', command(sock, 'mfffff3fc,4'), 'c33c5aa5')
    expect_error(sock, 'mfffff400,4')
    expect('PhyMemMode off', command(sock, 'Qqemu.PhyMemMode:0'), 'OK')
    text = monitor(sock, 'xp /1wx 0xfffff3fc')
    if '0xa55a3cc3' not in text:
        raise Failure('xp 0xfffff3fc: got %r' % text)
    text = monitor(sock, 'xp /1wx 0xfffff400')
    if 'Cannot access memory' not in text:
        raise Failure('xp 0xfffff400: got %r' % text)


def check_rom(sock):
    # QEMU lets a debugger's access write a ROM, so the server refuses the
    # write itself, before it writes any byte.
    for mode, base in ((1, ROM_BASE), (0, KERNEL_BASE + ROM_BASE)):
        expect('PhyMemMode %d' % mode,
               command(sock, 'Qqemu.PhyMemMode:%d' % mode), 'OK')
        word = command(sock, 'm%x,4' % base)
        other = struct.pack('<I', ~int(word, 16) & 0xffffffff).hex()
        expect_error(sock, 'M%x,4:%s' % (base, other))
        expect('m %x after the write' % base, command(sock, 'm%x,4' % base),
               word)
        expect('M %x' % (base - 4),
               command(sock, 'M%x,4:c33c5aa5' % (base - 4)), 'OK')
        expect_error(sock, 'M%x,4:01020304' % (base - 2))
        expect('m %x after the write' % (base - 4),
               command(sock, 'm%x,8' % (base - 4)), 'c33c5aa5' + word)


def check_console(sock, console):
    # A read would take the byte that waits, a write would print one.
    expect('PhyMemMode on', command(sock, 'Qqemu.PhyMemMode:1'), 'OK')
    expect_error(sock, 'm%x,4' % CON_DATA)
    expect_error(sock, 'M%x,4:41000000' % CON_DATA)
    if os.path.getsize(console) != 0:
        with open(console, 'rb') as f:
            raise Failure('M %x: the console printed %r' %
                          (CON_DATA, f.read()))
    expect('PhyMemMode off', command(sock, 'Qqemu.PhyMemMode:0'), 'OK')
    text = monitor(sock, 'xp /1wx 0x%x' % CON_DATA)
    if 'Cannot access memory' not in text:
        raise Failure('xp 0x%x: got %r' % (CON_DATA, text))


def check_cr3(sock):
    entry = '0x00400000 -> 0x00005000 -W'
    if entry not in monitor(sock, 'info registers'):
        raise Failure('the TLB has no entry %s after the run' % entry)
    # 0x00000fff stores as 0, the value cr3 holds.
    set_reg(sock, REG_CR3, 0x00000fff)
    expect_reg(sock, 'cr3 after P of its own value', REG_CR3, 0)
    if entry not in monitor(sock, 'info registers'):
        raise Failure('P of cr3 with its own value emptied the TLB')
    set_reg(sock, REG_CR3, 0x00001000)
    if entry in monitor(sock, 'info registers'):
        raise Failure('P of cr3 with a new value kept the TLB')


def run_to_end(sock):
    reply = command(sock, 'c')
    if not reply.startswith('T05'):
        raise Failure('c gave %r, not a T05 stop' % reply)
    print(','.join(fmt % get_reg(sock, n) for n, fmt in ROW))
    detach(sock)


def main():
    if sys.argv[1] == '-r':
        sock = connect(sys.argv[2])
        run_to_end(sock)
        sock.close()
        return

    sock = connect(sys.argv[1])
    park = int(sys.argv[2], 16)
    console = sys.argv[3]

    xml = read_target_xml(sock)
    for part in ('<architecture>alm</architecture>',
                 'href="alm-core.xml"', 'href="alm-sys.xml"',
                 'href="alm-dot.xml"'):
        if part not in xml:
            raise Failure('target.xml has no %s: %r' % (part, xml))
    reply = command(sock, 'g')
    if len(reply) != 104:
        raise Failure('g: got %d hex digits, not 104' % len(reply))

    check_registers(sock)
    check_high_page(sock)
    check_rom(sock)

    expect('m1000,4', command(sock, 'm1000,4'), '41424344')
    expect('M1000,4', command(sock, 'M1000,4:efbeadde'), 'OK')
    expect('M2000,4', command(sock, 'M2000,4:78563412'), 'OK')
    set_reg(sock, REG_IP, 0x00001000)
    monitor(sock, 'system_reset')
    expect('the data after the reset', command(sock, 'm1000,4'), '41424344')
    expect('free RAM after the reset', command(sock, 'm2000,4'), '78563412')
    expect_reg(sock, 'ip after the reset', REG_IP, 0x80800000)
    expect_reg(sock, 'r0 after the reset', REG_R0, 0)
    expect_reg(sock, 'flags after the reset', REG_FLAGS, 0x02)
    expect_reg(sock, 'cr0 after the reset', 16, 0x04)

    check_console(sock, console)
    run_to_park(sock, park, 'the first run')
    expect_reg(sock, 'r4 after the first run', REG_R4, CON_BYTE)
    check_cr3(sock)
    monitor(sock, 'system_reset')
    expect_reg(sock, 'ip after the second reset', REG_IP, 0x80800000)
    run_to_park(sock, park, 'the run after a reset')
    run_to_park(sock, park, 'a continue after the end')

    # A failing end, whose status the machine keeps for the detach.
    monitor(sock, 'system_reset')
    set_reg(sock, REG_IP, park)
    set_reg(sock, REG_R0, 0x5a)
    run_to_park(sock, park, 'the run of the hlt alone', 0x5a)
    detach(sock)
    sock.close()


if __name__ == '__main__':
    try:
        main()
    except (Failure, OSError, ValueError) as e:
        print('debug.py: %s' % e, file=sys.stderr)
        sys.exit(1)
