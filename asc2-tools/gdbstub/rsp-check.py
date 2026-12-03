#!/usr/bin/env python3
# rsp-check.py: drives asc_gdb over GDB's remote serial protocol, with no GDB,
# and checks its stops, registers, breakpoints, steps and memory.
#
# Usage: rsp-check.py GDB ASA REFTRACE ASM_DIR PROBE TMP
#
# GDB is the server, ASA the assembler, REFTRACE the reference tracer, ASM_DIR
# the assembly tests with their `tests.mk`, PROBE `gdb_probe.s`, and TMP an
# empty directory for the files the check makes. check.sh removes TMP.

import os
import re
import select
import socket
import struct
import subprocess
import sys

TIMEOUT = 60 # seconds; guards against a hang only

TEXT_BASE = 0x80800000
DATA_BASE = 0x80001000
PASS_CODE = 0x600d

REG_SP = 9
REG_IP = 0xb
REG_FLAGS = 0xc
REG_CR0 = 0x10
REG_KSP = 0x19
FLAG_U = 0x20

# The registers that `p` and `P` reach, with the mask of what a write keeps
REG_MASKS = {n: 0xffffffff for n in [0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11]}
REG_MASKS.update({
    REG_FLAGS: 0x3f,
    REG_CR0 + 0: 0x3f,
    REG_CR0 + 1: 0xffffffff,
    REG_CR0 + 2: 0xffffffff,
    REG_CR0 + 3: 0xfffff000,
    REG_CR0 + 4: 0x3f,
    REG_CR0 + 5: 0x077fffff,
    REG_CR0 + 6: 0xffffffff,
    REG_KSP: 0xffffffff,
    0x20: 0xffffffff, 0x21: 0xffffffff, 0x22: 0xffffffff,
    0x24: 0xffffffff, 0x25: 0xffffffff, 0x26: 0xffffffff,
})


class Failure(Exception):
    pass


def expect(what, got, want):
    if got != want:
        raise Failure('%s: got %r, expected %r' % (what, got, want))


def le_hex(val):
    return struct.pack('<I', val & 0xffffffff).hex()


def le_val(text):
    if not re.fullmatch(r'[0-9a-f]{8}', text):
        raise Failure('not a register: %r' % text)
    return struct.unpack('<I', bytes.fromhex(text))[0]


# The Protocol

class Rsp:
    """One connection: packets `$body#cs`, each acknowledged with `+`."""

    def __init__(self, rfd, wfd):
        self.rfd = rfd
        self.wfd = wfd
        self.buf = b''

    def byte(self):
        if not self.buf:
            ready, _, _ = select.select([self.rfd], [], [], TIMEOUT)
            if not ready:
                raise Failure('no answer in %d s' % TIMEOUT)
            self.buf = os.read(self.rfd, 65536)
            if not self.buf:
                raise Failure('the server closed the connection')
        b = self.buf[0]
        self.buf = self.buf[1:]
        return b

    def write(self, data):
        while data:
            data = data[os.write(self.wfd, data):]

    @staticmethod
    def frame(body):
        if isinstance(body, str):
            body = body.encode('latin-1')
        esc = bytearray()
        for b in body:
            if b in b'#$}*':
                esc += bytes([0x7d, b ^ 0x20])
            else:
                esc.append(b)
        return b'$' + bytes(esc) + b'#%02x' % (sum(esc) & 0xff)

    def send(self, body):
        frame = self.frame(body)
        for _ in range(3):
            self.write(frame)
            ack = self.byte()
            if ack == ord('+'):
                return
            if ack != ord('-'):
                raise Failure('expected an ack, got %r' % chr(ack))
        raise Failure('the server refused the packet %r' % body)

    def recv(self, ack=True):
        """The next packet's body; `ack=False` leaves the packet unacknowledged."""
        while self.byte() != ord('$'):
            pass
        raw = bytearray()
        while True:
            b = self.byte()
            if b == ord('#'):
                break
            raw.append(b)
        cs = int(chr(self.byte()) + chr(self.byte()), 16)
        if cs != sum(raw) & 0xff:
            raise Failure('bad checksum on %r' % bytes(raw))
        if ack:
            self.write(b'+')
        body = bytearray()
        it = iter(raw)
        for b in it:
            body.append(next(it) ^ 0x20 if b == 0x7d else b)
        return body.decode('latin-1')

    def ask(self, body):
        self.send(body)
        return self.recv()

    def reg(self, n):
        return le_val(self.ask('p%x' % n))

    def set_reg(self, n, val):
        return self.ask('P%x=%s' % (n, le_hex(val)))

    def regs(self):
        reply = self.ask('g')
        if not re.fullmatch(r'[0-9a-f]{104}', reply):
            raise Failure('bad g reply %r' % reply)
        return [le_val(reply[i:i + 8]) for i in range(0, 104, 8)]

    def mem(self, addr, size):
        data = b''
        while len(data) < size:
            n = min(1024, size - len(data))
            reply = self.ask('m%x,%x' % (addr + len(data), n))
            if not re.fullmatch(r'([0-9a-f]{2})+', reply):
                raise Failure('m%x,%x: got %r' % (addr + len(data), n, reply))
            data += bytes.fromhex(reply)
        return data


# The Programs

class Context:
    def __init__(self, argv):
        self.gdb, self.asa, self.reftrace, self.asm, probe, self.tmp = argv
        self.servers = []
        self.built = {}
        self.probe = os.path.abspath(probe)

    def source(self, name):
        return self.probe if name == 'gdb_probe' else os.path.join(self.asm, name + '.s')

    def side(self, name, ext):
        path = os.path.join(self.asm, name + ext)
        return path if os.path.exists(path) else None

    def build(self, name):
        """Assembles a program into a binary and an object; returns their paths."""
        if name not in self.built:
            out = os.path.join(self.tmp, name)
            for args in ([self.source(name), out + '.bin'], ['-c', self.source(name), out + '.o']):
                done = subprocess.run([self.asa] + args, stdout=subprocess.DEVNULL,
                                      stderr=subprocess.PIPE, timeout=TIMEOUT)
                if done.returncode != 0:
                    raise Failure('asa %s: %s' % (' '.join(args), done.stderr.decode()))
            self.built[name] = (out + '.bin', out + '.o')
        return self.built[name]

    def opts(self, name, out):
        """The options of the suite's run: events, console input and output, disk."""
        opts = []
        if self.side(name, '.events'):
            opts += ['-e', self.side(name, '.events')]
        if self.side(name, '.in'):
            opts += ['-i', self.side(name, '.in')]
        opts += ['-o', out]
        if self.side(name, '.disk'):
            img = os.path.join(self.tmp, name + '.img')
            with open(self.side(name, '.disk'), 'rb') as f:
                disk = f.read()
            with open(img, 'wb') as f:
                f.write(disk + bytes(16384))
            opts += ['-d', img]
        return opts

    def expected(self, name):
        path = self.side(name, '.expect')
        if path is None:
            return None
        with open(path, 'rb') as f:
            return f.read()


def read_file(path):
    with open(path, 'rb') as f:
        return f.read()


def image(path):
    """The text and the data of a binary of asa."""
    data = read_file(path)
    magic, data_size, text_size = struct.unpack_from('<III', data, 0)
    expect('magic of ' + path, magic, 0x61736232)
    text = data[12:12 + text_size]
    return text, data[12 + text_size:12 + text_size + data_size]


def symbols(path):
    """The addresses of the labels of an object of `asa -c`."""
    data = read_file(path)
    shoff, = struct.unpack_from('<I', data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from('<HHH', data, 0x2e)
    secs = [struct.unpack_from('<10I', data, shoff + i * shentsize) for i in range(shnum)]

    def name(strtab, off):
        start = secs[strtab][4] + off
        return data[start:data.index(b'\0', start)].decode()

    bases = {}
    for i, sec in enumerate(secs):
        bases[i] = {'.text': TEXT_BASE, '.data': DATA_BASE}.get(name(shstrndx, sec[0]))
    syms = {}
    for sec in secs:
        if sec[1] != 2: # SHT_SYMTAB
            continue
        for off in range(sec[4], sec[4] + sec[5], sec[9]):
            st_name, value, _, _, _, shndx = struct.unpack_from('<IIIBBH', data, off)
            if st_name and bases.get(shndx) is not None:
                syms[name(sec[6], st_name)] = bases[shndx] + value
    return syms


def suite_lists(asm):
    text = read_file(os.path.join(asm, 'tests.mk')).decode().replace('\\\n', ' ')
    lists = {}
    for line in text.splitlines():
        m = re.match(r'(EMU_TESTS|EMU_DOUBLE_FAULT_TESTS)=(.*)', line)
        if m:
            lists[m.group(1)] = m.group(2).split()
    return lists['EMU_TESTS'], lists['EMU_DOUBLE_FAULT_TESTS']


def stop_regs(path):
    """ip, cr1, cr2, cr4 and cr5 of a double fault's `.stop` line."""
    line = read_file(path).decode().strip()
    m = re.search(r'ip 0x(\w+): cr1 0x(\w+), cr2 0x(\w+), cr4 0x(\w+), cr5 0x(\w+)', line)
    return line, [int(v, 16) for v in m.groups()]


def reference(ctx, name, args=()):
    """The rows of `asc_reftrace ARGS` on a program, one per retired instruction."""
    binary, _ = ctx.build(name)
    out = os.path.join(ctx.tmp, name + '.trace.out')
    done = subprocess.run([ctx.reftrace] + list(args) + ['-o', out, binary], stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, timeout=TIMEOUT)
    lines = done.stdout.decode().split()
    if len(lines) < 2:
        raise Failure('the reference trace of %s is empty' % name)
    head = lines[0].split(',')
    return [dict(zip(head, (int(v, 16) for v in line.split(',')))) for line in lines[1:]]


def row_regs(row):
    """The 13 registers of `g` after a row of the reference trace."""
    sp = row['usp'] if row['flags'] & FLAG_U else row['ksp']
    return [row['r%d' % i] for i in range(8)] + [row['fp'], sp, row['lr'], row['next_ip'], row['flags']]


# The Server

class Server:
    """asc_gdb on a pipe: the protocol on its standard input and output."""

    def __init__(self, ctx, name, opts, bound=True, tag='', start=None, env=None):
        self.ctx = ctx
        self.log = os.path.join(ctx.tmp, '%s%s.log' % (name, tag))
        args = [start or ctx.gdb] + (['-n', '100000000'] if bound else []) + opts + [ctx.build(name)[0]]
        with open(self.log, 'wb') as log:
            # A server started by another name runs in the scratch folder,
            # where no file of the description is
            self.proc = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log,
                                         cwd=ctx.tmp if start else None, env=env)
        ctx.servers.append(self.proc)
        self.rsp = Rsp(self.proc.stdout.fileno(), self.proc.stdin.fileno())

    def wait(self, rc):
        try:
            got = self.proc.wait(timeout=TIMEOUT)
        except subprocess.TimeoutExpired:
            raise Failure('the server did not exit in %d s' % TIMEOUT)
        expect('exit status', got, rc)

    def kill(self):
        self.rsp.send('k')
        self.wait(0)

    def stderr(self):
        return read_file(self.log).decode('latin-1')


def tcp_server(ctx, name, opts):
    """asc_gdb on TCP ports that it picks; returns it with its ports."""
    args = [ctx.gdb] + opts + [ctx.build(name)[0]]
    proc = subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                            stderr=subprocess.PIPE)
    ctx.servers.append(proc)
    ports = {}
    text = b''
    want = 2 if '-c' in opts else 1
    while len(ports) < want:
        ready, _, _ = select.select([proc.stderr], [], [], TIMEOUT)
        chunk = os.read(proc.stderr.fileno(), 4096) if ready else b''
        if not chunk:
            raise Failure('no port in the output %r' % text)
        text += chunk
        ports = dict(re.findall(r'Waiting for (a debugger|a console) on port (\d+)\n', text.decode()))
    return proc, ports


def connect(port):
    """A client's socket that, as GDB's does, sends each small write at once."""
    sock = socket.create_connection(('127.0.0.1', int(port)), timeout=TIMEOUT)
    sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    return sock


# The Checks

def check_program(ctx, name, double_fault):
    """Each program from reset to its end under `c`, with dirty RAM as the suite runs it."""
    binary, _ = ctx.build(name)
    out = os.path.join(ctx.tmp, name + '.out')
    srv = Server(ctx, name, ['-D'] + ctx.opts(name, out))
    rsp = srv.rsp
    expect('? at reset', rsp.ask('?'), 'T05')
    text, data = image(binary)
    expect('the text', rsp.mem(TEXT_BASE, len(text)), text)
    expect('the data', rsp.mem(DATA_BASE, len(data)), data)
    reply = rsp.ask('c')
    if double_fault:
        expect('the stop', reply, 'T05dfault:1;')
        _, want = stop_regs(ctx.side(name, '.stop'))
        got = [rsp.reg(n) for n in [REG_IP, REG_CR0 + 1, REG_CR0 + 2, REG_CR0 + 4, REG_CR0 + 5]]
        expect('ip, cr1, cr2, cr4, cr5', got, want)
    else:
        expect('the stop', reply, 'T05park:1;')
        expect('r0', rsp.reg(0), PASS_CODE)
    expect('g against p', rsp.regs(), [rsp.reg(n) for n in range(13)])
    srv.kill()
    if ctx.expected(name) is not None:
        expect('the console', read_file(out), ctx.expected(name))


def check_bound(ctx):
    """`-n 100` stops after the 100th instruction, where `asc_reftrace -n 100` ends."""
    rows = reference(ctx, 'cpu_add_sub', ['-n', '100'])
    expect('rows of the reference trace', len(rows), 100)
    srv = Server(ctx, 'cpu_add_sub', ['-n', '100', '-o', os.path.join(ctx.tmp, 'bound.out')], bound=False)
    expect('the stop', srv.rsp.ask('c'), 'T05bound:1;')
    expect('registers at the bound', srv.rsp.regs(), row_regs(rows[99]))
    srv.kill()


def check_registers(ctx):
    srv = Server(ctx, 'cpu_add_sub', ['-o', os.path.join(ctx.tmp, 'regs.out')])
    rsp = srv.rsp
    expect('flags at reset', rsp.reg(REG_FLAGS) & FLAG_U, 0)

    # Each register keeps its own value; none of them writes another
    values = {}
    for n, mask in REG_MASKS.items():
        val = (0x9e3779b9 * (n + 1)) & 0xffffffff
        if n == REG_FLAGS:
            val &= ~FLAG_U # stays in kernel mode
        expect('P%x' % n, rsp.set_reg(n, val), 'OK')
        values[n] = val & mask
    for n, val in values.items():
        expect('p%x' % n, rsp.reg(n), val)
    for n in [REG_CR0 + 7, REG_CR0 + 8]:
        expect('P%x' % n, rsp.set_reg(n, 0x1), 'E01')
    for n in [0x1a, 0x23, 0x27, 0x30]:
        expect('p%x' % n, rsp.ask('p%x' % n), 'E00')
    expect('P without a value', rsp.ask('P1'), 'E16')

    # sp is the stack pointer of the mode: ksp in kernel mode, usp (cr6) in user mode
    expect('P sp', rsp.set_reg(REG_SP, 0x11112220), 'OK')
    expect('P cr6', rsp.set_reg(REG_CR0 + 6, 0x33334440), 'OK')
    expect('ksp after P sp', rsp.reg(REG_KSP), 0x11112220)
    expect('sp in kernel mode', rsp.reg(REG_SP), 0x11112220)
    expect('P flags', rsp.set_reg(REG_FLAGS, FLAG_U), 'OK')
    expect('sp in user mode', rsp.reg(REG_SP), 0x33334440)
    expect('P flags', rsp.set_reg(REG_FLAGS, 0), 'OK')

    # A G that enters user mode with a new sp writes sp first, into ksp
    regs = rsp.regs()
    regs[REG_SP] = 0x55556660
    regs[REG_FLAGS] = FLAG_U
    expect('G', rsp.ask('G' + ''.join(le_hex(v) for v in regs)), 'OK')
    expect('ksp after G', rsp.reg(REG_KSP), 0x55556660)
    expect('sp after G', rsp.reg(REG_SP), 0x33334440)
    expect('G of a short packet', rsp.ask('G0000'), 'E16')
    srv.kill()


def check_steps(ctx):
    """`s` against the reference trace, one instruction at a time."""
    rows = reference(ctx, 'cpu_add_sub')
    srv = Server(ctx, 'cpu_add_sub', ['-o', os.path.join(ctx.tmp, 'steps.out')])
    rsp = srv.rsp
    count = min(200, len(rows))
    for k in range(count):
        row = rows[k]
        reply = rsp.ask('s')
        if reply != 'T05' and not (k == count - 1 and row['halted'] and reply == 'T05park:1;'):
            raise Failure('step %d: got %r' % (k + 1, reply))
        expect('registers after step %d' % (k + 1), rsp.regs(), row_regs(row))
    srv.kill()


def check_break(ctx):
    """Breakpoints of both kinds at the handler of an invalid instruction."""
    binary, obj = ctx.build('cpu_excpt_invalid')
    syms = symbols(obj)
    handler = syms['on_invalid']
    text, _ = image(binary)
    srv = Server(ctx, 'cpu_excpt_invalid', ['-o', os.path.join(ctx.tmp, 'break.out')])
    rsp = srv.rsp

    # Removing one kind leaves the other at the same address
    expect('Z0', rsp.ask('Z0,%x,4' % handler), 'OK')
    expect('Z1', rsp.ask('Z1,%x,4' % handler), 'OK')
    expect('z1', rsp.ask('z1,%x,4' % handler), 'OK')
    expect('the stop at Z0', rsp.ask('c'), 'T05')
    expect('ip at the breakpoint', rsp.reg(REG_IP), handler)
    expect('cr1 at the breakpoint', rsp.reg(REG_CR0 + 1), syms['_bad_1'])
    # A breakpoint is kept beside memory: the instruction's bytes are the program's
    off = handler - TEXT_BASE
    expect('the instruction at the breakpoint', rsp.mem(handler, 4), text[off:off + 4])

    expect('z0', rsp.ask('z0,%x,4' % handler), 'OK')
    expect('Z1', rsp.ask('Z1,%x,4' % handler), 'OK')
    expect('the stop at Z1', rsp.ask('c'), 'T05')
    expect('ip at the breakpoint', rsp.reg(REG_IP), handler)
    expect('cr1 at the breakpoint', rsp.reg(REG_CR0 + 1), syms['_bad_2'])
    expect('the instruction at the breakpoint', rsp.mem(handler, 4), text[off:off + 4])
    expect('z1', rsp.ask('z1,%x,4' % handler), 'OK')
    expect('the end', rsp.ask('c'), 'T05park:1;')
    expect('r0', rsp.reg(0), PASS_CODE)
    srv.kill()


def check_probe(ctx):
    """An interrupt of a running program, and a write that the program reads."""
    _, obj = ctx.build('gdb_probe')
    flag = symbols(obj)['flag']
    srv = Server(ctx, 'gdb_probe', ['-o', os.path.join(ctx.tmp, 'probe.out')])
    rsp = srv.rsp
    rsp.send('c')
    rsp.write(b'\x03')
    expect('the stop', rsp.recv(), 'T02')
    expect('M', rsp.ask('M%x,4:02000000' % flag), 'OK')
    expect('m after M', rsp.ask('m%x,4' % flag), '02000000')
    expect('X', rsp.ask(b'X%x,4:\x01\x00\x00\x00' % flag), 'OK')
    expect('m after X', rsp.ask('m%x,4' % flag), '01000000')
    expect('X of a wrong length', rsp.ask(b'X%x,4:\x01' % flag), 'E16')
    expect('the end', rsp.ask('c'), 'T05park:1;')
    expect('r0', rsp.reg(0), PASS_CODE)
    srv.kill()


def check_empty_write(ctx):
    """
    A write of no bytes, GDB's probe for `X`, leaves the instruction cache as
    it is. At the second indirect call of cpu_icache the cache holds `five`
    where RAM holds `nine`, and the program parks with its pass code only if
    the call runs `five`.
    """
    name = 'cpu_icache'
    copy = 0x800100a0 # where the program copies `five`, then `nine`
    calls = [row['ip'] for row in reference(ctx, name) if row['next_ip'] == copy]
    srv = Server(ctx, name, ['-o', os.path.join(ctx.tmp, 'empty.out')])
    rsp = srv.rsp
    expect('Z0', rsp.ask('Z0,%x,4' % calls[1]), 'OK')
    expect('the stop at the second call', rsp.ask('c'), 'T05')
    expect('ip at the second call', rsp.reg(REG_IP), calls[1])
    expect('X of no bytes', rsp.ask(b'X%x,0:' % DATA_BASE), 'OK')
    expect('z0', rsp.ask('z0,%x,4' % calls[1]), 'OK')
    expect('the end', rsp.ask('c'), 'T05park:1;')
    expect('r0', rsp.reg(0), PASS_CODE)
    srv.kill()


def check_console_reads(ctx):
    """
    A read of the console's registers answers an error and takes no byte. The
    input is queued at the first step; a probes the registers after every step,
    b does not, and both follow the reference trace to the park. The step
    after which the trace enters the handler ends at the handler's entry: the
    registers of its row, ip at the handler, and the row's ip and flags in
    cr1 and cr4. The fixture is long enough that a compares its registers
    after at least 1000 steps that follow its first probe.
    """
    name = 'rp_console'
    _, obj = ctx.build(name)
    handler = symbols(obj)['on_rp']
    rows = reference(ctx, name, ['-i', ctx.side(name, '.in')])
    outs = [os.path.join(ctx.tmp, 'console-%d.out' % i) for i in range(2)]
    a = Server(ctx, name, ctx.opts(name, outs[0]), tag='-a')
    b = Server(ctx, name, ctx.opts(name, outs[1]), tag='-b')
    entries = {'a': 0, 'b': 0}
    compared = 0
    for k, row in enumerate(rows):
        want = 'T05park:1;' if k == len(rows) - 1 else 'T05'
        enters = k + 1 < len(rows) and rows[k + 1]['ip'] == handler and row['next_ip'] != handler
        for tag, srv in (('a', a), ('b', b)):
            expect('%s: step %d' % (tag, k + 1), srv.rsp.ask('s'), want)
            if tag == 'a':
                for addr in [0x80ff0014, 0x80f00000]:
                    reply = a.rsp.ask('m%x,4' % addr)
                    if not reply.startswith('E'):
                        raise Failure('m%x,4 after step %d: got %r' % (addr, k + 1, reply))
            regs = srv.rsp.regs()
            if tag == 'a' and k > 0:
                compared += 1
            if not enters:
                expect('%s: registers after step %d' % (tag, k + 1), regs, row_regs(row))
                continue
            entries[tag] += 1
            saved = [srv.rsp.reg(REG_CR0 + 1), srv.rsp.reg(REG_CR0 + 4)]
            expect('%s: registers at the handler after step %d' % (tag, k + 1), regs[:9] + [regs[10], regs[11]],
                   row_regs(row)[:9] + [row['lr'], handler])
            expect('%s: cr1 and cr4 at the handler after step %d' % (tag, k + 1), saved, [row['next_ip'], row['flags']])
    # The handler runs twice for the three bytes, as the program checks
    expect('the interrupts taken', entries, {'a': 2, 'b': 2})
    if compared < 1000:
        raise Failure('a compared its registers after only %d steps that follow its first probe' % compared)
    ctrl = [REG_CR0 + i for i in range(7)] + [REG_KSP]
    expect('control registers', [a.rsp.reg(n) for n in ctrl], [b.rsp.reg(n) for n in ctrl])
    for srv in (a, b):
        srv.kill()
    for out in outs:
        expect('the console', read_file(out), ctx.expected(name))


def check_tlb(ctx):
    """Memory reads through the page tables leave the remembered translations alone."""
    srv = Server(ctx, 'mmu_tlb', ['-o', os.path.join(ctx.tmp, 'tlb.out')])
    rsp = srv.rsp
    expect('the end', rsp.ask('c'), 'T05park:1;')
    # The CPU remembers 0x00430000 as 0xa5a5a000, where no memory is
    expect('m of the remembered page', rsp.ask('m430000,4'), 'E14')
    expect('X of its entry', rsp.ask(b'X800110c0,4:\x03\x90\x02\x00'), 'OK')
    expect('m after the entry changed', rsp.ask('m430000,4'), 'E14')
    # cr3 keeps only the page's address, so a write that differs from it in
    # the low 12 bits alone stores the value it holds, changes nothing, and
    # the stale entry stays
    expect('cr3', rsp.reg(REG_CR0 + 3), 0x10000)
    expect('P cr3 of its own page', rsp.set_reg(REG_CR0 + 3, 0x10001), 'OK')
    expect('cr3 after the write of its own page', rsp.reg(REG_CR0 + 3), 0x10000)
    expect('m after cr3 is written with its own page', rsp.ask('m430000,4'), 'E14')
    # Two writes to cr3 that change it flush the remembered translations
    expect('P cr3', rsp.set_reg(REG_CR0 + 3, 0x12000), 'OK')
    expect('P cr3', rsp.set_reg(REG_CR0 + 3, 0x10000), 'OK')
    expect('m after the flush', rsp.ask('m430000,4'), '99090000')
    # A page that is mapped and not remembered: the read does not fill a place
    expect('X of an entry', rsp.ask(b'X80011200,4:\x03\x90\x02\x00'), 'OK')
    expect('m of a mapped page', rsp.ask('m480000,4'), '99090000')
    expect('X of the entry', rsp.ask(b'X80011200,4:\x03\xa0\x02\x00'), 'OK')
    expect('m after the entry changed', rsp.ask('m480000,4'), 'aa0a0000')
    expect('m of an unmapped page', rsp.ask('m490000,4'), 'E14')
    srv.kill()


XML_FILES = ['target.xml', 'alm-core.xml', 'alm-sys.xml', 'alm-dot.xml']


def description(rsp, annex):
    """A file of the target's description, read in parts as a debugger reads it."""
    xml = ''
    while True:
        reply = rsp.ask('qXfer:features:read:%s:%x,100' % (annex, len(xml)))
        if reply[:1] not in ('m', 'l'):
            raise Failure('qXfer of %s: got %r' % (annex, reply))
        xml += reply[1:]
        if reply[0] == 'l':
            return xml.encode('latin-1')


def check_packets(ctx):
    srv = Server(ctx, 'cpu_add_sub', ['-o', os.path.join(ctx.tmp, 'packets.out')])
    rsp = srv.rsp
    expect('vMustReplyEmpty', rsp.ask('vMustReplyEmpty'), '')
    expect('Z2', rsp.ask('Z2,80001000,4'), '')
    expect('qSupported', rsp.ask('qSupported:swbreak+;xmlRegisters=i386'), 'PacketSize=1000;qXfer:features:read+')
    expect('qAttached', rsp.ask('qAttached'), '1')
    expect('vCont?', rsp.ask('vCont?'), 'vCont;c;s')
    expect('Hg0', rsp.ask('Hg0'), 'OK')
    expect('qRcmd of an unknown command', rsp.ask('qRcmd,' + b'help'.hex()), '')
    expect('m with junk', rsp.ask('m80800000,4x'), 'E16')

    # C and S carry a signal and are refused: the machine does not move
    expect('C05', rsp.ask('C05'), '')
    expect('S05;80800004', rsp.ask('S05;80800004'), '')
    expect('ip after C and S', rsp.reg(REG_IP), TEXT_BASE)

    # The one thread is 1; an action for another thread is refused, and
    # vCont takes the first action that names thread 1
    rows = reference(ctx, 'cpu_add_sub')
    expect('vCont;c:2', rsp.ask('vCont;c:2'), 'E16')
    expect('vCont;s:1', rsp.ask('vCont;s:1'), 'T05')
    expect('vCont;s:p1.1', rsp.ask('vCont;s:p1.1'), 'T05')
    expect('ip after two steps', rsp.reg(REG_IP), rows[1]['next_ip'])
    expect('vCont;c:2;s:1', rsp.ask('vCont;c:2;s:1'), 'T05')
    expect('ip after three steps', rsp.reg(REG_IP), rows[2]['next_ip'])

    for annex in XML_FILES:
        expect(annex, description(rsp, annex), read_file(os.path.join(os.path.dirname(ctx.gdb), annex)))

    # A packet of exactly PacketSize bytes is taken; one byte more is refused
    head = b'X80002000,ff2:'
    data = bytes(b for b in range(256) if b not in b'#$}*') * 17
    data = data[:0x1000 - len(head)]
    expect('X of 0x1000 bytes', rsp.ask(head + data), 'OK')
    expect('the bytes of the X', rsp.mem(0x80002000, len(data)), data)
    try:
        rsp.send(b'X80002000,ff3:' + data + b'a')
        raise Failure('a packet of 0x1001 bytes was taken')
    except Failure as e:
        if 'refused' not in str(e):
            raise
    expect('? after a refused packet', rsp.ask('?'), 'T05')

    for i in range(64):
        expect('Z0 %d' % i, rsp.ask('Z0,%x,4' % (TEXT_BASE + 4 * i)), 'OK')
    expect('Z0 of a breakpoint that is set', rsp.ask('Z0,%x,4' % TEXT_BASE), 'OK')
    expect('Z0 65', rsp.ask('Z0,%x,4' % (TEXT_BASE + 4 * 64)), 'E28')

    # A reset keeps the breakpoints: c stops at the one at the reset vector
    # before its instruction runs, and the next c stops at the next one
    expect('qRcmd reset', rsp.ask('qRcmd,' + b'reset'.hex()), 'OK')
    at_reset = rsp.regs()
    expect('ip after reset', at_reset[REG_IP], TEXT_BASE)
    expect('c after reset', rsp.ask('c'), 'T05')
    expect('registers at the reset breakpoint', rsp.regs(), at_reset)
    expect('c from the reset breakpoint', rsp.ask('c'), 'T05')
    ip = rsp.reg(REG_IP)
    if not TEXT_BASE < ip < TEXT_BASE + 4 * 64:
        raise Failure('c from the reset breakpoint stopped at 0x%08x' % ip)
    srv.kill()


def check_tcp(ctx):
    """
    A debugger and a console on TCP. The debugger comes first, and the console
    connects while the machine stands at reset. The program is stepped, one
    run of one step each, to the end of its first line, which the console has
    then. The debugger leaves with a breakpoint set and comes back without it.
    """
    name = 'rp_console'
    _, obj = ctx.build(name)
    done_4 = symbols(obj)['_done_4']
    rows = reference(ctx, name, ['-i', ctx.side(name, '.in')])
    count = next(k for k, row in enumerate(rows) if row['next_ip'] == done_4) + 1
    proc, ports = tcp_server(ctx, name, ['-g', '0', '-c', '0', '-i', ctx.side(name, '.in')])
    gdb = connect(ports['a debugger'])
    rsp = Rsp(gdb.fileno(), gdb.fileno())
    expect('? on attach', rsp.ask('?'), 'T05')
    expect('ip at reset', rsp.reg(REG_IP), TEXT_BASE)
    con = connect(ports['a console'])
    got = Rsp(con.fileno(), con.fileno())
    want = ctx.expected(name)
    first = want[:want.index(b'\n') + 1]
    for k in range(count):
        expect('step %d' % (k + 1), rsp.ask('s'), 'T05')
    expect('ip after the steps', rsp.reg(REG_IP), done_4)
    expect('the first line', bytes(got.byte() for _ in range(len(first))), first)
    expect('the end', rsp.ask('c'), 'T05park:1;')
    expect('the rest', bytes(got.byte() for _ in range(len(want) - len(first))), want[len(first):])

    # Breakpoints belong to the connection that set them
    expect('Z0 before D', rsp.ask('Z0,%x,4' % done_4), 'OK')
    expect('D', rsp.ask('D'), 'OK')
    gdb.close()
    gdb = connect(ports['a debugger'])
    rsp = Rsp(gdb.fileno(), gdb.fileno())
    expect('? after D', rsp.ask('?'), 'T05park:1;')
    expect('r0', rsp.reg(0), PASS_CODE)
    expect('qRcmd reset', rsp.ask('qRcmd,' + b'reset'.hex()), 'OK')
    expect('c past the breakpoint of the last debugger', rsp.ask('c'), 'T05park:1;')
    rsp.send('k')
    expect('exit status', proc.wait(timeout=TIMEOUT), 0)
    gdb.close()
    con.close()


def check_tcp_late_console(ctx, state):
    """
    A console that connects after the program's end gets at once the output
    that waited for it, whatever the server waits for then: the next packet
    of the debugger that ran the program ('idle'), the rest of a packet that
    the debugger has begun ('packet'), the debugger's acknowledgement of the
    stop reply ('ack'), or a debugger, after the last has left with D
    ('detached'). The console connects after the reply that puts the server
    in that wait.
    """
    name = 'rp_console'
    proc, ports = tcp_server(ctx, name, ['-g', '0', '-c', '0', '-i', ctx.side(name, '.in')])
    gdb = connect(ports['a debugger'])
    rsp = Rsp(gdb.fileno(), gdb.fileno())
    if state == 'ack':
        rsp.send('c')
        expect('the end', rsp.recv(ack=False), 'T05park:1;')
    else:
        expect('the end', rsp.ask('c'), 'T05park:1;')
    p0 = Rsp.frame('p0')
    if state == 'packet':
        # `?`, the acknowledgement of its reply and the start of `p0` go in
        # one write, so the server has read them all when it replies to `?`
        rsp.write(Rsp.frame('?') + b'+' + p0[:3])
        expect('the ack of ?', rsp.byte(), ord('+'))
        expect('?', rsp.recv(ack=False), 'T05park:1;')
    elif state == 'detached':
        expect('D', rsp.ask('D'), 'OK')
        gdb.close()
    con = connect(ports['a console'])
    want = ctx.expected(name)
    got = Rsp(con.fileno(), con.fileno())
    expect('the console', bytes(got.byte() for _ in range(len(want))), want)
    if state == 'idle':
        expect('c at the park', rsp.ask('c'), 'T05park:1;')
    elif state == 'packet':
        rsp.write(p0[3:])
        expect('the ack of p0', rsp.byte(), ord('+'))
        expect('r0 from the rest of p0', le_val(rsp.recv()), PASS_CODE)
    elif state == 'ack':
        rsp.write(b'+')
        expect('r0 after the ack', rsp.reg(0), PASS_CODE)
    else:
        gdb = connect(ports['a debugger'])
        rsp = Rsp(gdb.fileno(), gdb.fileno())
    rsp.send('k')
    expect('exit status', proc.wait(timeout=TIMEOUT), 0)
    gdb.close()
    con.close()


def check_tcp_running(ctx):
    """
    `-r` runs at once; a debugger that attaches stops the machine. The dot
    that the program prints reaches the console only from a machine that
    runs, so the debugger comes after it.
    """
    proc, ports = tcp_server(ctx, 'gdb_probe', ['-g', '0', '-c', '0', '-r'])
    con = connect(ports['a console'])
    expect('the dot', Rsp(con.fileno(), con.fileno()).byte(), ord('.'))
    gdb = connect(ports['a debugger'])
    rsp = Rsp(gdb.fileno(), gdb.fileno())
    expect('? on attach', rsp.ask('?'), 'T05')
    # The machine has left the reset vector and holds the address of `flag`
    # in r1
    ip = rsp.reg(REG_IP)
    if ip == TEXT_BASE or rsp.reg(1) == 0:
        raise Failure('the machine is still at reset: ip 0x%08x' % ip)
    rsp.send('k')
    expect('exit status', proc.wait(timeout=TIMEOUT), 0)
    gdb.close()
    con.close()


def check_detach(ctx):
    """After D on the standard input the program runs to its end."""
    out = os.path.join(ctx.tmp, 'detach.out')
    srv = Server(ctx, 'rp_console', ctx.opts('rp_console', out), tag='-detach')
    expect('D', srv.rsp.ask('D'), 'OK')
    srv.proc.stdin.close()
    srv.wait(0)
    expect('the console', read_file(out), ctx.expected('rp_console'))

    srv = Server(ctx, 'cpu_double_fault', ['-o', os.path.join(ctx.tmp, 'detach-df.out')], tag='-detach')
    expect('D', srv.rsp.ask('D'), 'OK')
    srv.proc.stdin.close()
    srv.wait(3)
    line, _ = stop_regs(ctx.side('cpu_double_fault', '.stop'))
    expect('the report', srv.stderr().splitlines()[:1], [line])


def check_place(ctx):
    """The description is beside the server's file, however the server is started."""
    folder, name = os.path.split(ctx.gdb)
    link = os.path.join(ctx.tmp, 'link')
    os.symlink(ctx.gdb, link)
    starts = [('a link', link, None), ('the bare name', name, {'PATH': folder})]
    for tag, start, env in starts:
        srv = Server(ctx, 'cpu_add_sub', ['-o', os.path.join(ctx.tmp, 'place.out')],
                     tag='-place', start=start, env=env)
        for annex in XML_FILES:
            expect('%s by %s' % (annex, tag), description(srv.rsp, annex),
                   read_file(os.path.join(folder, annex)))
        srv.kill()


def main():
    if len(sys.argv) != 7:
        print('Usage: rsp-check.py GDB ASA REFTRACE ASM_DIR PROBE TMP', file=sys.stderr)
        return 2
    ctx = Context(sys.argv[1:])
    parks, double_faults = suite_lists(ctx.asm)

    checks = [('%s' % n, lambda n=n: check_program(ctx, n, False)) for n in parks]
    checks += [('%s' % n, lambda n=n: check_program(ctx, n, True)) for n in double_faults]
    checks += [
        ('bound', lambda: check_bound(ctx)),
        ('registers', lambda: check_registers(ctx)),
        ('steps', lambda: check_steps(ctx)),
        ('breakpoint', lambda: check_break(ctx)),
        ('interrupt and write', lambda: check_probe(ctx)),
        ('empty write', lambda: check_empty_write(ctx)),
        ('console reads', lambda: check_console_reads(ctx)),
        ('tlb', lambda: check_tlb(ctx)),
        ('packets', lambda: check_packets(ctx)),
        ('place', lambda: check_place(ctx)),
        ('tcp', lambda: check_tcp(ctx)),
        ('tcp late console', lambda: check_tcp_late_console(ctx, 'idle')),
        ('tcp late console in a packet', lambda: check_tcp_late_console(ctx, 'packet')),
        ('tcp late console before an ack', lambda: check_tcp_late_console(ctx, 'ack')),
        ('tcp late console after D', lambda: check_tcp_late_console(ctx, 'detached')),
        ('tcp running', lambda: check_tcp_running(ctx)),
        ('detach', lambda: check_detach(ctx)),
    ]

    failed = 0
    try:
        for name, check in checks:
            try:
                check()
                print('passed: %s' % name)
            except (Failure, OSError, subprocess.SubprocessError) as e:
                print('FAILED: %s: %s' % (name, e))
                failed += 1
            for proc in ctx.servers:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
            ctx.servers = []
    finally:
        for proc in ctx.servers:
            if proc.poll() is None:
                proc.kill()
                proc.wait()

    print('%d of %d checks passed' % (len(checks) - failed, len(checks)))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
