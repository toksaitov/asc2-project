#!/usr/bin/env python3
"""Checks that `bridge.py check --steps` counts the requests of the CPU alone.

A stand-in for the bridge answers the monitor's commands that the steps give,
as the firmware answers them, on three machines: a board with no FPGA of the
8 MB build, the 8 MB build beside a bridge without the 8 MB mode, which keeps
the FPGA's pairing write in `trace` and counts it in `stat`, and the 8 MB
build paired, whose bridge counts the FPGA's own transactions in `stat` and
keeps them out of `trace`. On each the steps must pass, and must fail when the
CPU sends a request while it is held, after `stop`, or repeats one after
`stop`.

    steps_test.py BRIDGE_PY SCRATCH_DIR
"""

import importlib.util
import os
import sys
import tempfile

TRACE_SIZE = 32     # requests that the firmware's `trace` shows
RUN_REQUESTS = 40   # requests of the CPU between `go` and `stop`, more than `trace` shows
POLLS = 3           # transactions of the FPGA's own while the paired bridge does one command
HDR_FETCH = 0x2c    # a fetch of a word in kernel mode, as the chip sends it
PAIR_WRITE = (0xa6, 0xfe0000, 0xa5010080) # the FPGA's pairing write: header, address and data
ERROR = 1

# The first instructions of a program, (address, instruction), as the emulator runs them
PROGRAM = [(0x0000, 0x00000990), (0x0004, 0x12340011), (0x0008, 0x00000a90), (0x000c, 0x0000fff0)]

PLAIN, UNPAIRED, PAIRED = "no 8 MB FPGA", "8 MB FPGA, bridge of v1", "8 MB FPGA, paired"
MACHINES = (PLAIN, UNPAIRED, PAIRED)

# The planted faults, each with what the steps must answer
HELD_FETCH, LATE_FETCH, LATE_REPEAT = "a fetch while held", "a fetch after stop", "a repeat after stop"
HELD = "the CPU has sent 1 requests although it is held from the start"
AFTER_STOP = "the chip sends requests after `stop`"
FAULTS = ((HELD_FETCH, HELD), (LATE_FETCH, AFTER_STOP), (LATE_REPEAT, AFTER_STOP))


class StandIn:
    """Answers the monitor's commands of `check_steps` for one machine, with one planted fault or none."""

    def __init__(self, machine, fault):
        self.machine = machine
        self.fault = fault
        self.trace = []     # (header, address, data, answer) of every request in `trace`
        self.requests = 0   # what `stat` counts
        self.repeats = 0
        self.fetches = 0
        self.next = 0       # the instruction that the CPU fetches next
        self.is_stopped = False
        self.has_run = False    # the CPU has run freely since its reset

    def request(self, header, address, data, answer=0):
        self.trace.append((header, address, data, answer))
        self.requests += 1

    def fetch(self):
        address, inst = PROGRAM[self.next % len(PROGRAM)]
        self.next += 1
        self.fetches += 1
        self.request(HDR_FETCH, address, inst)
        return f"fetch {address:08x}: {inst:08x}"

    def forget(self):
        pass

    def must(self, line, timeout=5.0):
        # The paired FPGA reads the bridge's orders all the time, and a faulty CPU goes on after `stop`
        if self.machine == PAIRED:
            self.requests += POLLS
        if self.is_stopped and self.has_run and self.fault == LATE_FETCH:
            self.fetch()
        if self.is_stopped and self.has_run and self.fault == LATE_REPEAT:
            self.repeats += 1
            self.requests += 1
        words = line.split()
        lines = []
        if line == "run stopped":
            self.trace, self.requests, self.repeats, self.fetches = [], 0, 0, 0
            # The pairing write: refused and kept in `trace` by a bridge of v1, done and kept out by one paired
            if self.machine == UNPAIRED:
                self.request(*PAIR_WRITE, ERROR)
            elif self.machine == PAIRED:
                self.requests += 1
            if self.fault == HELD_FETCH:
                self.fetch()
            self.is_stopped = True
        elif words[0] == "step":
            lines = [self.fetch() for _ in range(int(words[1]) if len(words) > 1 else 1)]
        elif line == "go":
            for _ in range(RUN_REQUESTS):
                self.fetch()
            self.is_stopped = False
            self.has_run = True
        elif line == "stop":
            self.is_stopped = True
        elif line == "trace":
            first = max(len(self.trace) - TRACE_SIZE, 0)
            lines = [f"{i}: header {h:02x} address {a:08x} data {d:08x} answer {s}"
                     for i, (h, a, d, s) in enumerate(self.trace) if i >= first]
            return lines, f"ok trace {len(self.trace)}"
        elif line == "stat":
            return [], (f"ok stat running=1 clock_hz=50000000 requests={self.requests} repeats={self.repeats} "
                        f"recoveries=0 stopped={int(self.is_stopped)} fetches={self.fetches}")
        else:
            raise ValueError(f"the stand-in has no command '{line}'")
        return lines, f"ok {line}"


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: steps_test.py BRIDGE_PY SCRATCH_DIR")
    spec = importlib.util.spec_from_file_location("bridge", sys.argv[1])
    bridge = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(bridge)
    # The stand-in answers at once, so the waits for the chip are left out
    bridge.time.sleep = lambda seconds: None

    with tempfile.TemporaryDirectory(dir=sys.argv[2]) as scratch:
        trace = os.path.join(scratch, "steps.trace")
        with open(trace, "w") as trace_file:
            # The registers count only with `--regs`, which the stand-in does not answer
            trace_file.write(",".join(("ip", "inst") + bridge.REG_NAMES) + "\n")
            trace_file.writelines(f"{address:08x},{inst:08x}" + ",0" * len(bridge.REG_NAMES) + "\n"
                                  for address, inst in PROGRAM)

        for machine in MACHINES:
            for fault, wanted in ((None, None),) + FAULTS:
                got = bridge.check_steps(StandIn(machine, fault), trace, False)
                if got != wanted:
                    print(f"steps_test: FAIL: {machine}, {fault or 'no fault'}: the steps returned {got!r}, "
                          f"and should return {wanted!r}")
                    sys.exit(1)
    print(f"passed: steps_test ({len(MACHINES)} machines, the FPGA's pairing write left out, "
          f"{len(MACHINES) * len(FAULTS)} planted requests of the CPU caught)")


if __name__ == "__main__":
    main()
