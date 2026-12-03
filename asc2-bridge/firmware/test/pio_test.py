"""
The handshake program of the bridge (`rpbus.pio`) on a small model of a PIO
state machine, against pulses on REQ.

    python3 -I pio_test.py program.h

`program.h` is what `pioasm -o c-sdk rpbus.pio` writes: the instructions,
the two places to start at (`rise` and `fall`), and the range that wraps.
The model knows the instructions that the program uses, with the optional
side-set bit of the program and delays of up to three cycles. One step of
the model is one cycle of the system clock. The model has no synchronisers
on its inputs; they delay every pin by the same two cycles.

Checked: a clean change of REQ is an event, on both edges, and the byte on
the bus is sampled; a pulse shorter than four cycles is no event, alone,
as one of two, in a row of pulses of every period and number, and before
the real change; none of these pushes a sample or takes a command; after a
pulse the real change is looked at in full; a byte is driven with the line
"the bridge drives" high; the program stops with its outputs off when the
chip drives.
"""

import re
import sys

UIO_SHIFT = 24 # the IN pins start at REQ and wrap around: uio is in the top byte
SHORT = 4      # cycles: a pulse shorter than this is no event
SETTLE = 60    # cycles within which an event must have come
MASK = 0xffffffff


class Machine:
    def __init__(self, code, wrap_target, wrap):
        self.code = code
        self.wrap_target = wrap_target
        self.wrap = wrap
        self.pc = wrap_target
        self.x = 0
        self.y = 0
        self.osr = 0
        self.osr_cnt = 32
        self.isr = 0
        self.isr_cnt = 0
        self.delay = 0
        self.tx = []          # command words that wait
        self.rx = []          # samples pushed
        self.out_pins = 0     # the eight bus pins as the bridge would drive them
        self.pindirs = 0
        self.ack = 0
        self.side = 0
        self.irq = 0
        self.uio = 0          # what the chip puts on the bus
        self.req = 0
        self.chip_drives = 0
        self.cycle = 0
        self.ack_changes = [] # cycles at which ACK changed

    def pins(self):
        return ((self.uio & 0xff) << UIO_SHIFT) | self.req

    def step(self):
        self.cycle += 1
        if self.delay:
            self.delay -= 1
            return

        inst = self.code[self.pc]
        op = inst >> 13
        field = (inst >> 8) & 0x1f
        has_side = field >> 4
        side = (field >> 3) & 1
        delay = field & 7
        arg = inst & 0xff
        next_pc = self.wrap_target if self.pc == self.wrap else self.pc + 1
        stalled = False

        if op == 0:   # JMP
            cond = arg >> 5
            addr = arg & 0x1f
            if cond == 0:
                taken = True
            elif cond == 1:
                taken = self.x == 0
            elif cond == 2:
                taken = self.x != 0
                self.x = (self.x - 1) & MASK
            elif cond == 3:
                taken = self.y == 0
            elif cond == 4:
                taken = self.y != 0
                self.y = (self.y - 1) & MASK
            elif cond == 5:
                taken = self.x != self.y
            elif cond == 6:
                taken = self.chip_drives == 1
            else:
                raise ValueError("a JMP that the model does not know")
            if taken:
                next_pc = addr
        elif op == 1: # WAIT for a pin
            if (arg >> 5) & 3 != 1:
                raise ValueError("a WAIT that the model does not know")
            stalled = ((self.pins() >> (arg & 0x1f)) & 1) != (arg >> 7)
        elif op == 2: # IN, which shifts left and pushes at 32 bits
            cnt = (arg & 0x1f) or 32
            if arg >> 5 != 0:
                raise ValueError("an IN that the model does not know")
            self.isr = ((self.isr << cnt) | (self.pins() & ((1 << cnt) - 1))) & MASK
            self.isr_cnt = min(32, self.isr_cnt + cnt)
            if self.isr_cnt >= 32:
                self.rx.append(self.isr)
                self.isr = 0
                self.isr_cnt = 0
        elif op == 3: # OUT, which shifts right
            cnt = (arg & 0x1f) or 32
            data = self.osr & ((1 << cnt) - 1)
            self.osr >>= cnt
            self.osr_cnt = min(32, self.osr_cnt + cnt)
            dst = arg >> 5
            if dst == 0:
                self.out_pins = data & 0xff
            elif dst == 1:
                self.x = data
            elif dst == 2:
                self.y = data
            elif dst == 3:
                pass
            elif dst == 4:
                self.pindirs = data & 0xff
            else:
                raise ValueError("an OUT that the model does not know")
        elif op == 4: # PULL block
            if arg != 0xa0:
                raise ValueError("a PUSH or PULL that the model does not know")
            if self.tx:
                self.osr = self.tx.pop(0)
                self.osr_cnt = 0
            else:
                stalled = True
        elif op == 5: # MOV
            dst = arg >> 5
            how = (arg >> 3) & 3
            src = arg & 7
            value = {0: self.pins(), 1: self.x, 2: self.y, 3: 0, 6: self.isr, 7: self.osr}.get(src)
            if value is None or how > 1:
                raise ValueError("a MOV that the model does not know")
            if how == 1:
                value = ~value & MASK
            if dst == 1:
                self.x = value
            elif dst == 2:
                self.y = value
            elif dst == 6:
                self.isr = value
                self.isr_cnt = 0
            elif dst == 7:
                self.osr = value
                self.osr_cnt = 0
            else:
                raise ValueError("a MOV that the model does not know")
        elif op == 6: # IRQ nowait 0
            if arg != 0:
                raise ValueError("an IRQ that the model does not know")
            self.irq = 1
        else:         # SET
            dst = arg >> 5
            if dst == 1:
                self.x = arg & 0x1f
            elif dst == 2:
                self.y = arg & 0x1f
            elif dst == 0:
                level = arg & 1
                if level != self.ack:
                    self.ack_changes.append(self.cycle)
                self.ack = level
            else:
                raise ValueError("a SET that the model does not know")

        if has_side:
            self.side = side
        if not stalled:
            self.pc = next_pc
            self.delay = delay

    def run(self, cycles):
        for _ in range(cycles):
            self.step()


def load(path):
    """The program of a header that `pioasm -o c-sdk` wrote."""
    text = open(path).read()

    def number(name):
        return int(re.search(r"#define rpbus_" + name + r" (\d+)", text).group(1))

    code = [int(word, 16) for word in re.findall(r"^\s*0x([0-9a-f]{4}), //", text, re.M)]
    return {
        "code": code,
        "wrap_target": number("wrap_target"),
        "wrap": number("wrap"),
        "rise": number("offset_rise"),
        "fall": number("offset_fall"),
    }


def fresh(program, level, cmds=None):
    """A machine that waits for REQ to leave `level`, with ACK at that level and the commands `cmds` in its queue."""
    m = Machine(program["code"], program["wrap_target"], program["wrap"])
    m.req = level
    m.ack = level
    m.pc = program["fall"] if level else program["rise"]
    m.tx = list(cmds) if cmds else [0] * 8
    m.run(20)
    m.ack_changes = []
    return m


def main():
    program = load(sys.argv[1])
    errors = 0

    def check(ok, text):
        nonlocal errors
        if not ok:
            errors += 1
            print("FAIL: " + text)

    def untouched(m, cmds):
        """No event: ACK as it was, no sample pushed, no command taken."""
        return not m.ack_changes and not m.rx and len(m.tx) == cmds

    for level in (0, 1):
        edge = "rise" if level == 0 else "fall"

        # A clean change is one event, and the byte on the bus is sampled
        m = fresh(program, level)
        m.uio = 0xa5
        m.req = 1 - level
        m.run(SETTLE)
        check(len(m.ack_changes) == 1 and m.ack == 1 - level, f"{edge}: a clean change of REQ is one event")
        check([word >> UIO_SHIFT for word in m.rx] == [0xa5], f"{edge}: the byte on the bus is sampled at the event")
        check(m.pindirs == 0 and m.side == 0, f"{edge}: the bridge drives nothing after a receive")

        # One pulse shorter than four cycles is no event
        for width in range(1, SHORT):
            m = fresh(program, level)
            cmds = len(m.tx)
            m.req = 1 - level
            m.run(width)
            m.req = level
            m.run(4 * SETTLE)
            check(untouched(m, cmds), f"{edge}: a pulse of {width} cycles is no event")

        # Two short pulses are no event, whatever the time between them
        for width in range(1, SHORT):
            for gap in range(1, 40):
                m = fresh(program, level)
                cmds = len(m.tx)
                for _ in range(2):
                    m.req = 1 - level
                    m.run(width)
                    m.req = level
                    m.run(gap)
                m.run(4 * SETTLE)
                if not untouched(m, cmds):
                    check(False, f"{edge}: two pulses of {width} cycles, {gap} cycles apart, are no event")
                    break

        # A row of short pulses is no event: every width, every period,
        # every number of pulses, and every cycle of the program's loop at
        # which the row can start
        for width in range(1, SHORT):
            for period in range(width + 1, 24):
                for count in (3, 4, 8, 20):
                    for phase in range(8):
                        m = fresh(program, level)
                        m.run(phase)
                        cmds = len(m.tx)
                        for _ in range(count):
                            m.req = 1 - level
                            m.run(width)
                            m.req = level
                            m.run(period - width)
                        m.run(4 * SETTLE)
                        if not untouched(m, cmds):
                            check(False, f"{edge}: a row of {count} pulses of {width} cycles, one every {period} cycles, "
                                         f"is no event (ACK changes {len(m.ack_changes)}, samples {len(m.rx)}, "
                                         f"commands taken {cmds - len(m.tx)})")
                            break
                    else:
                        continue
                    break
                else:
                    continue
                break

        # A pulse, then the real change: the change is looked at in full, so
        # a second pulse right after the first is not taken for it
        for gap in range(1, 40):
            m = fresh(program, level)
            m.req = 1 - level
            m.run(1)
            m.req = level
            m.run(gap)
            m.req = 1 - level
            start = m.cycle
            m.run(SETTLE)
            ok = len(m.ack_changes) == 1 and m.ack_changes[0] - start >= SHORT
            if not ok:
                check(False, f"{edge}: after a pulse the real change, {gap} cycles later, is looked at for {SHORT} cycles before the event")
                break

        # The time from a clean change to the ACK, which sets the pace of the bus
        m = fresh(program, level)
        m.req = 1 - level
        start = m.cycle
        m.run(SETTLE)
        if m.ack_changes:
            print(f"{edge}: ACK changes {m.ack_changes[0] - start} cycles after a clean change of REQ (a receive)")

    # A byte is driven with the line "the bridge drives" high, and released again
    m = fresh(program, 0, [0x3c | 0x100 | (0xff << 9), 0, 0])
    m.req = 1
    m.run(SETTLE)
    check(m.out_pins == 0x3c and m.pindirs == 0xff and m.side == 1 and m.ack == 1, "a byte is driven with the line of the bridge's driving high")
    m.req = 0
    m.run(SETTLE)
    check(m.pindirs == 0 and m.side == 0 and m.ack == 0, "the bus is released at the next event")

    # The chip drives when the bridge is about to: outputs off, the interrupt, no ACK
    m = fresh(program, 0, [0x3c | 0x100 | (0xff << 9), 0])
    m.chip_drives = 1
    m.req = 1
    m.run(SETTLE)
    check(m.pindirs == 0 and m.side == 0 and m.irq == 1 and not m.ack_changes, "the program stops with its outputs off when the chip drives")

    if errors:
        print(f"FAILED: {errors} checks")
        sys.exit(1)
    print("passed: pio_test")


if __name__ == "__main__":
    main()
