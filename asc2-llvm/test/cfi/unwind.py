#!/usr/bin/env python3
"""Checks the call frame information of a program against a run of it.

    unwind.py ELF TRACE          TRACE is the trace of `asc_reftrace` for the
                                 image of ELF, or - for the standard input
    unwind.py ELF TRACE --bin DIR
                                 the same, with `llvm-dwarfdump` and
                                 `llvm-objdump` taken from DIR instead of
                                 build/bin of asc2-llvm
    unwind.py ELF TRACE --runtime FILE
                                 the same, and every row in a function
                                 named in FILE, one name a line, must lie
                                 in an FDE
    unwind.py --self-test        replays stores that name `ip` at known
                                 addresses and checks the words they leave

The script reads the FDEs of `.debug_frame` and the instructions of the ELF.
A row of the trace holds the registers after its instruction, which are the
state at the row's `next_ip`. The trace has no memory, so the script replays
it: memory starts as the image's segments and zeros, as it does in a run
without `-r`, and each `push`, `sr`, `srh` and `srb` stores the value its
instruction names, read from the registers of the row before. `push flags`
stores the flags of that row, and `push ip` the address of the `push`
itself, which is what `ip` reads as (asc.h), as a source and as the base of
`sr r0 8(ip)`.

A function's entry state is the row of the `call` whose `next_ip` is the
function's first address, or of the `jmp` there from another function: the
CFA is that row's `sp`, the return address its `lr`, and the callee-saved
registers `r4`-`r7` and `fp` its values. At every row whose `next_ip` lies in
an FDE, the script computes from the FDE's rule at that address the CFA, the
return address and the callee-saved registers, a saved one read from the
replayed memory, and compares them with the entry state of the function on
top of its call stack. A `ret` inside that function takes it off the stack.
A `jmp` into the body of a function on the stack, as `__builtin_longjmp`
makes, takes the functions above it off: the innermost activation of the
target's function whose entry CFA the rule at the target gives. That may be
an older activation of the function that jumps, so a `jmp` within one
function is matched in the same way.
Every row must have a rule for `lr`, the return address column: `[CFA-4]`
once the prologue has saved it, `same` before that and after the epilogue,
from the CIE. The rule itself is checked after a `push lr` and a `pop lr`
of the function: `[CFA-N]` naming the slot of the push, and `same`, since a
rule wrong there can still give the right value while both copies agree.
A register with `same` or with no rule holds its own value. A register with
`undefined` has no value to compare: `__builtin_longjmp`, once it has
loaded the `sp` of its target, leaves its own frame below `sp` and gives
the caller's registers up. The rule is a difference anywhere else, since a
debugger would lose the caller's value: it is accepted only at the row of
that jump, the row of an `lr` into `sp` in the function that puts `sp` at
or above its entry CFA and is followed by a `jmp` through a register. An
ordinary reload of `sp`, as an epilogue may make, is followed by other
code, and the rule there is a difference.
A register saved in memory must have its slot at or above `sp`: a slot below
`sp` is free for the next push or interrupt, so a rule left pointing there
after the epilogue has released it is wrong even while the stale slot still
holds the value.

A row outside the FDEs is not checked, unless it lies in a function named
by `--runtime`: a runtime library built without call frame information
would leave its functions out of the check, so such a row is a difference.

It prints the first differences, then a line with the counts, and exits with
1 when it has found a difference or had no row to check.
"""

import argparse
import bisect
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BIN = os.path.join(HERE, '..', '..', 'build', 'bin')

# The registers a function keeps for its caller, as AlmCallingConv.td says.
SAVED = ('r4', 'r5', 'r6', 'r7', 'fp')
# The registers of a trace row, besides `sp`.
COLUMNS = ('r0', 'r1', 'r2', 'r3', 'r4', 'r5', 'r6', 'r7', 'fp', 'lr')
# Bit 5 of the flags selects the user stack pointer, `usp`, over `ksp`.
FLAG_USER = 0x20
SHOWN = 10
# The rule of a register whose value is lost
UNDEFINED = 'undefined'
# The fields of an activation on the call stack of check(): its FDE, and its
# entry CFA, return address and saved registers
FDE, CFA, RA, ENTRY = range(4)

FDE_LINE = re.compile(r'^[0-9a-f]+ [0-9a-f]+ [0-9a-f]+ FDE cie=[0-9a-f]+ pc=([0-9a-f]+)\.\.\.([0-9a-f]+)$')
ROW_LINE = re.compile(r'^\s+0x([0-9a-f]+): CFA=(.*)$')
CFA_RULE = re.compile(r'^([A-Z0-9]+)([+-][0-9]+)?$')
REG_RULE = re.compile(r'^([A-Z0-9]+)=(?:\[CFA([+-][0-9]+)\]|(same)|(undefined))$')
FUNCTION_LINE = re.compile(r'^([0-9a-f]+) <(.+)>:$')
CODE_LINE = re.compile(r'^\s*([0-9a-f]+):')
MEMORY = re.compile(r'^(-?0x[0-9a-f]+|-?[0-9]+)\(([a-z0-9]+)\)$')


class Failure(Exception):
    pass


def run(argv):
    result = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if result.returncode != 0:
        raise Failure('Failed to run %s: %s' % (' '.join(argv), result.stderr.strip()))
    return result.stdout


def read_frames(dwarfdump, elf):
    """The FDEs: (start, end, rows), a row (address, CFA register, CFA offset, {register: offset}).

    The offset of a register that keeps its value, `same`, is None, and of
    one whose value is lost UNDEFINED.
    """
    fdes = []
    for line in run([dwarfdump, '--debug-frame', elf]).splitlines():
        match = FDE_LINE.match(line)
        if match:
            fdes.append((int(match.group(1), 16), int(match.group(2), 16), []))
            continue
        match = ROW_LINE.match(line)
        if not match:
            continue
        address = int(match.group(1), 16)
        if not fdes or not fdes[-1][0] <= address < fdes[-1][1]:
            raise Failure('Invalid row outside its FDE: %s' % line.strip())
        rules = match.group(2).split(': ')
        cfa = CFA_RULE.match(rules[0])
        if not cfa or len(rules) > 2:
            raise Failure('Invalid CFA rule: %s' % line.strip())
        saved = {}
        if len(rules) == 2:
            for rule in rules[1].split(', '):
                reg = REG_RULE.match(rule)
                if not reg:
                    raise Failure('Invalid register rule: %s' % line.strip())
                if reg.group(3):
                    saved[reg.group(1).lower()] = None
                elif reg.group(4):
                    saved[reg.group(1).lower()] = UNDEFINED
                else:
                    saved[reg.group(1).lower()] = int(reg.group(2))
        fdes[-1][2].append((address, cfa.group(1).lower(), int(cfa.group(2) or 0), saved))
    return fdes


def parse_value(text):
    return int(text, 0) if not text.startswith('-') else -int(text[1:], 0)


def read_code(objdump, elf):
    """The instructions by address, (mnemonic, operands), and the function names by address."""
    code = {}
    names = {}
    for line in run([objdump, '-d', elf]).splitlines():
        match = FUNCTION_LINE.match(line)
        if match:
            names[int(match.group(1), 16)] = match.group(2)
            continue
        match = CODE_LINE.match(line)
        parts = line.split('\t')
        if not match or len(parts) < 2:
            continue
        operands = parts[2].split() if len(parts) > 2 else []
        code[int(match.group(1), 16)] = (parts[1].strip(), operands)
    return code, names


def store_of(mnemonic, operands):
    """What a storing instruction writes: (bytes, source, offset, base), or None."""
    if mnemonic == 'push' and len(operands) == 1:
        source = operands[0]
        if source[0] in '-0123456789':
            source = parse_value(source)
        return (4, source, -4, 'sp')
    if mnemonic in ('sr', 'srh', 'srb') and len(operands) == 2:
        memory = MEMORY.match(operands[1])
        if not memory:
            raise Failure('Invalid store: %s %s' % (mnemonic, ' '.join(operands)))
        size = {'sr': 4, 'srh': 2, 'srb': 1}[mnemonic]
        return (size, operands[0], parse_value(memory.group(1)), memory.group(2))
    return None


def read_image(elf):
    """The bytes of the loadable segments by address."""
    with open(elf, 'rb') as file:
        data = file.read()
    if data[:4] != b'\x7fELF' or data[4] != 1 or data[5] != 1:
        raise Failure('Invalid ELF, not 32-bit little-endian: %s' % elf)
    phoff = struct.unpack_from('<I', data, 28)[0]
    phentsize, phnum = struct.unpack_from('<HH', data, 42)
    memory = {}
    for i in range(phnum):
        kind, offset, vaddr, _, filesz, _ = struct.unpack_from('<6I', data, phoff + i * phentsize)
        if kind == 1:
            for j in range(filesz):
                memory[vaddr + j] = data[offset + j]
    return memory


def load(memory, address):
    return sum(memory.get((address + i) & 0xffffffff, 0) << (8 * i) for i in range(4))


def replay(memory, store, ip, before):
    """Writes into memory what the store at ip writes, with the registers before it.

    `ip` reads as the address of the instruction itself, as a source and as
    a base, as `cpu_sr` and `cpu_push` of asc.h have it.
    """
    size, source, offset, base = store
    if isinstance(source, int):
        value = source
    elif source == 'ip':
        value = ip
    else:
        value = before[source]
    address = (ip if base == 'ip' else before[base]) + offset
    for i in range(size):
        memory[(address + i) & 0xffffffff] = (value >> (8 * i)) & 0xff


def self_test():
    """Replays stores that name `ip` and checks the words they leave; returns the failures."""
    before = dict.fromkeys(COLUMNS + ('flags',), 0)
    before.update(r0=0x12345678, sp=0x80002000)
    cases = (
        (0x80800010, 'sr', ['r0', '0x8(ip)'], 0x80800018, 0x12345678),
        (0x80800020, 'sr', ['ip', '-0x4(ip)'], 0x8080001c, 0x80800020),
        (0x80800030, 'srh', ['r0', '0x2(ip)'], 0x80800032, 0x5678),
        (0x80800040, 'srb', ['ip', '0(ip)'], 0x80800040, 0x40),
        (0x80800050, 'push', ['ip'], 0x80001ffc, 0x80800050),
    )
    failures = []
    for ip, mnemonic, operands, address, word in cases:
        memory = {}
        try:
            replay(memory, store_of(mnemonic, operands), ip, before)
            got = load(memory, address)
        except (Failure, KeyError) as error:
            got = 'an error, %r' % error
        else:
            if got == word:
                continue
            got = '%#x' % got
        failures.append('%s %s at %#x leaves %s at %#x, %#x expected' % (mnemonic, ' '.join(operands), ip, got, address, word))
    return failures


def rule_of(offset):
    if offset is None:
        return 'same'
    if offset == UNDEFINED:
        return offset
    return '[CFA%+d]' % offset


def function_of(names, starts, address):
    """The name of the function that holds address, or None."""
    i = bisect.bisect_right(starts, address) - 1
    return names[starts[i]] if i >= 0 else None


def name_of(names, starts, address):
    i = bisect.bisect_right(starts, address) - 1
    if i < 0:
        return '%#x' % address
    return '%s+%#x' % (names[starts[i]], address - starts[i])


def check(elf, trace, tools, runtime=frozenset()):
    fdes = read_frames(os.path.join(tools, 'llvm-dwarfdump'), elf)
    code, names = read_code(os.path.join(tools, 'llvm-objdump'), elf)
    memory = read_image(elf)
    stores = {address: store_of(*insn) for address, insn in code.items()}
    starts = sorted(names)

    # The FDE and the rule at each instruction an FDE covers.
    first = {fde[0]: fde for fde in fdes}
    covered = {}
    for fde in fdes:
        start, end, rows = fde
        if not rows or rows[0][0] != start:
            raise Failure('Invalid FDE at %#x: no rule at its start' % start)
        addresses = [row[0] for row in rows]
        for address in code:
            if start <= address < end:
                covered[address] = (fde, rows[bisect.bisect_right(addresses, address) - 1])

    header = trace.readline().rstrip('\n').split(',')
    try:
        index = {name: header.index(name) for name in COLUMNS + ('order', 'ip', 'next_ip', 'ksp', 'usp', 'flags')}
    except ValueError:
        raise Failure('Invalid trace header: %s' % ','.join(header))

    stack = []
    before = None
    rows = calls = differences = 0
    checked = set()
    helpers = set()
    for line in trace:
        fields = line.rstrip('\n').split(',')
        regs = {name: int(fields[index[name]], 16) for name in COLUMNS}
        user = int(fields[index['flags']], 16) & FLAG_USER
        regs['sp'] = int(fields[index['usp' if user else 'ksp']], 16)
        regs['flags'] = int(fields[index['flags']], 16)
        ip = int(fields[index['ip']], 16)
        next_ip = int(fields[index['next_ip']], 16)

        store = stores.get(ip)
        if store is not None and before is not None:
            replay(memory, store, ip, before)

        mnemonic, operands = code.get(ip, ('', []))
        callee = first.get(next_ip)
        inside = covered.get(ip)
        if callee is not None and (mnemonic == 'call' or mnemonic == 'jmp' and (inside is None or inside[0] is not callee)):
            entry = [callee, regs['sp'], regs['lr'], {name: regs[name] for name in SAVED}]
            if mnemonic == 'jmp' and stack:
                stack[-1] = entry
            else:
                stack.append(entry)
                calls += 1
        elif mnemonic == 'ret' and stack and inside is not None and inside[0] is stack[-1][FDE]:
            stack.pop()
        elif mnemonic == 'jmp' and inside is not None and covered.get(next_ip) is not None:
            # A branch within the activation on top gives its entry CFA and
            # finds it first; a longjmp finds the activation it returns to.
            target, (_, cfa_reg, cfa_offset, _) = covered[next_ip]
            cfa = (regs[cfa_reg] + cfa_offset) & 0xffffffff
            for depth in range(len(stack) - 1, -1, -1):
                if stack[depth][FDE] is target and stack[depth][CFA] == cfa:
                    del stack[depth + 1:]
                    break
        # The row of the jump of a longjmp: its frame lies below `sp`.
        jump, target = code.get(next_ip, ('', []))
        released = (mnemonic == 'lr' and operands[-1:] == ['sp'] and stack and inside is not None and
                    inside[0] is stack[-1][FDE] and regs['sp'] >= stack[-1][CFA] and
                    jump == 'jmp' and len(target) == 1 and target[0] in COLUMNS)

        before = regs
        here = covered.get(next_ip)
        if here is None:
            if runtime and function_of(names, starts, next_ip) in runtime:
                if differences < SHOWN:
                    print('unwind: %s (order %s): no FDE, in a function of the runtime' % (name_of(names, starts, next_ip), fields[index['order']]))
                differences += 1
            continue
        fde, (_, cfa_reg, cfa_offset, saved) = here
        where = '%s (order %s)' % (name_of(names, starts, next_ip), fields[index['order']])
        found = []
        if not stack or stack[-1][FDE] is not fde:
            found.append('reached by no call')
        else:
            _, entry_cfa, entry_ra, entry_saved = stack[-1]
            cfa = (regs[cfa_reg] + cfa_offset) & 0xffffffff
            if cfa != entry_cfa:
                found.append('the CFA is %#x, %#x at the entry' % (cfa, entry_cfa))
            if 'lr' not in saved:
                found.append('no rule for lr')
            elif saved['lr'] == UNDEFINED:
                if not released:
                    found.append('lr is undefined outside the jump of a longjmp')
            else:
                ra = regs['lr'] if saved['lr'] is None else load(memory, cfa + saved['lr'])
                if ra != entry_ra:
                    found.append('the return address is %#x, %#x at the entry' % (ra, entry_ra))
            for name in SAVED:
                if saved.get(name) == UNDEFINED:
                    if not released:
                        found.append('%s is undefined outside the jump of a longjmp' % name)
                    continue
                value = regs[name] if saved.get(name) is None else load(memory, cfa + saved[name])
                if value != entry_saved[name]:
                    found.append('%s is %#x, %#x at the entry' % (name, value, entry_saved[name]))
            for name in ('lr',) + SAVED:
                if saved.get(name) not in (None, UNDEFINED) and (cfa + saved[name]) & 0xffffffff < regs['sp']:
                    found.append('the slot of %s at %#x is below sp %#x' % (name, (cfa + saved[name]) & 0xffffffff, regs['sp']))
            # The rule of lr itself where the prologue saves it and the epilogue
            # restores it: a wrong rule there can still give the right value.
            if operands == ['lr'] and mnemonic in ('push', 'pop') and inside is not None and inside[0] is fde and 'lr' in saved:
                if mnemonic == 'push':
                    expected = (regs['sp'] - cfa + 0x80000000) % 0x100000000 - 0x80000000
                else:
                    expected = None
                if saved['lr'] != expected:
                    found.append('the rule of lr after %s lr is %s, %s expected' % (mnemonic, rule_of(saved['lr']), rule_of(expected)))
        rows += 1
        checked.add(fde[0])
        if names.get(fde[0]) in runtime:
            helpers.add(fde[0])
        if found:
            if differences < SHOWN:
                print('unwind: %s: %s' % (where, '; '.join(found)))
            differences += 1
    return rows, len(checked), len(helpers), calls, differences


def main():
    parser = argparse.ArgumentParser(description='Check the call frame information of a program against a run of it.')
    parser.add_argument('elf', nargs='?')
    parser.add_argument('trace', nargs='?')
    parser.add_argument('--bin', default=BIN)
    parser.add_argument('--runtime')
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    if args.self_test:
        failures = self_test()
        for failure in failures:
            print('unwind: self-test: %s' % failure)
        print('unwind: self-test: %d failures' % len(failures))
        return 1 if failures else 0
    if args.trace is None:
        parser.error('the ELF and the trace are required')
    name = os.path.basename(args.elf)
    try:
        runtime = frozenset()
        if args.runtime is not None:
            with open(args.runtime) as names:
                runtime = frozenset(names.read().split())
            if not runtime:
                raise Failure('Invalid runtime list %s: no name' % args.runtime)
        if args.trace == '-':
            counts = check(args.elf, sys.stdin, args.bin, runtime)
        else:
            with open(args.trace) as trace:
                counts = check(args.elf, trace, args.bin, runtime)
    except (Failure, OSError) as error:
        print('unwind: %s: %s' % (name, error))
        return 1
    rows, functions, helpers, calls, differences = counts
    of_runtime = ', %d of the runtime' % helpers if runtime else ''
    print('unwind: %s: %d rows in %d functions%s, %d calls, %d differences' % (name, rows, functions, of_runtime, calls, differences))
    return 1 if differences or not rows else 0


if __name__ == '__main__':
    sys.exit(main())
