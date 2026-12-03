#!/usr/bin/env python3
# debug.py: QEMU's debug reads through the page tables, with the protocol
# of rsp-check.py over the gdbstub of `qemu-system-alm`.
#
# Usage: debug.py QEMU ASA REFTRACE RSP_CHECK TMP
#
# The program is debug_soft.s of this directory. In each mode, normal and
# lockstep, QEMU stops it at `stop`, where the TLB holds the page 0x400000
# and not the page 0x401000. A read of 0x401000 must give its bytes, and a
# read of the unmapped 0x402000 an error, as must a read of the bridge's
# registers through each kind of translation: the TLB at 0x404000, the
# page table at 0x403000 and the kernel window at 0x80ff0000. A write of
# 8 bytes at 0x7feffc, whose first word lands on the entry of 0x7ff000 in
# the page table and maps it to 0x23000, must put its second word in
# 0x22000, the page that 0x7ff000 named when the write began; a second
# such write, whose first word unmaps 0x7ff000, must be written whole, its
# second word in 0x23000. The kernel window reads the pages. After `c`
# the run must end as the run without the reads ends, and as `asc_reftrace`
# ends: parked with 0x600d in r0, which is the status 0, and with the same
# `end-file` row. At the end the machine stops for the debugger; the check
# ends it with `k`. TMP is an empty directory for the files the check
# makes; the caller removes it.
#
# SPDX-License-Identifier: GPL-2.0-or-later

import importlib.util
import os
import subprocess
import sys

TIMEOUT = 60 # seconds; guards against a hang only

REG_R0 = 0


def load_rsp_check(path):
    spec = importlib.util.spec_from_file_location('rsp_check', path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def read_text(path):
    with open(path) as f:
        return f.read()


def main():
    if len(sys.argv) != 6:
        sys.exit('Usage: debug.py QEMU ASA REFTRACE RSP_CHECK TMP')
    qemu, asa, reftrace, rsp_check, tmp = sys.argv[1:]
    rc = load_rsp_check(rsp_check)
    expect = rc.expect

    source = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'debug_soft.s')
    binary = os.path.join(tmp, 'debug_soft.bin')
    obj = os.path.join(tmp, 'debug_soft.o')
    subprocess.run([asa, source, binary], check=True, timeout=TIMEOUT)
    subprocess.run([asa, '-c', source, obj], check=True, timeout=TIMEOUT)
    stop = rc.symbols(obj)['stop']

    ref = subprocess.run([reftrace, binary], stdout=subprocess.PIPE, timeout=TIMEOUT)
    expect('the status of asc_reftrace', ref.returncode, 0)
    last = ref.stdout.decode().splitlines()[-1] + '\n'

    for mode in ['off', 'on']:
        name = 'lockstep' if mode == 'on' else 'normal'
        end = os.path.join(tmp, 'plain.%s.end' % mode)
        args = [qemu, '-M', 'asc2,lockstep=%s,end-file=%s' % (mode, end),
                '-display', 'none', '-monitor', 'none', '-serial', 'none',
                '-bios', binary]
        plain = subprocess.run(args, stdout=subprocess.DEVNULL, timeout=TIMEOUT)
        expect('%s: the status of the run without reads' % name, plain.returncode, 0)
        expect('%s: the end row of the run without reads' % name, read_text(end), last)

        end = os.path.join(tmp, 'debug.%s.end' % mode)
        args = [qemu, '-M', 'asc2,lockstep=%s,end-file=%s' % (mode, end),
                '-display', 'none', '-monitor', 'none', '-serial', 'none',
                '-S', '-gdb', 'stdio', '-bios', binary]
        proc = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        try:
            rsp = rc.Rsp(proc.stdout.fileno(), proc.stdin.fileno())
            expect('%s: Z0 at stop' % name, rsp.ask('Z0,%x,4' % stop), 'OK')
            reply = rsp.ask('c')
            expect('%s: the stop at stop' % name, reply[:3], 'T05')
            expect('%s: ip at the stop' % name, rsp.reg(rc.REG_IP), stop)
            expect('%s: z0 at stop' % name, rsp.ask('z0,%x,4' % stop), 'OK')
            expect('%s: m of the page in the TLB' % name, rsp.ask('m400000,4'), '00010000')
            expect('%s: m of the page out of the TLB' % name, rsp.ask('m401000,4'), '01010000')
            expect('%s: m of an unmapped page' % name, rsp.ask('m402000,4')[:1], 'E')
            expect('%s: m of the page out of the TLB, again' % name, rsp.ask('m401000,4'), '01010000')
            expect('%s: m of the device page in the TLB' % name, rsp.ask('m404000,4')[:1], 'E')
            expect('%s: m of the device page out of the TLB' % name, rsp.ask('m403000,4')[:1], 'E')
            expect('%s: m of the device page in the kernel window' % name, rsp.ask('m80ff0000,4')[:1], 'E')
            # The first word of each write lands on the entry of 0x7ff000;
            # the second word goes where 0x7ff000 led when the write began.
            expect('%s: M of a write that remaps its second page' % name,
                   rsp.ask('M7feffc,8:0330020044332211'), 'OK')
            expect('%s: the entry that the write remapped' % name, rsp.ask('m80011ffc,4'), '03300200')
            expect('%s: the old page of the write' % name, rsp.ask('m80022000,4'), '44332211')
            expect('%s: the new page of the write' % name, rsp.ask('m80023000,4'), '00000000')
            expect('%s: M of a write that unmaps its second page' % name,
                   rsp.ask('M7feffc,8:0000000088776655'), 'OK')
            expect('%s: the entry that the write cleared' % name, rsp.ask('m80011ffc,4'), '00000000')
            expect('%s: the page of the write' % name, rsp.ask('m80023000,4'), '88776655')
            expect('%s: m of the page unmapped' % name, rsp.ask('m7ff000,4')[:1], 'E')
            reply = rsp.ask('c')
            expect('%s: the stop at the end of the run' % name, reply[:3], 'T05')
            expect('%s: r0 at the end of the run' % name, rsp.reg(REG_R0), 0x600d)
            expect('%s: the end row of the run with reads' % name, read_text(end), last)
            rsp.send('k')
            proc.wait(timeout=TIMEOUT)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
        print('debug.py: %s: passed' % name)


if __name__ == '__main__':
    try:
        main()
    except Exception as e:
        print('debug.py: FAILED: %s' % e, file=sys.stderr)
        sys.exit(1)
