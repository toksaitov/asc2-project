# Errata of Almurut II

The design of the chip is frozen as it went to the Tiny Tapeout shuttle TTSKY26e: commit 4384875 of [ttsky26e-almurut2](https://github.com/toksaitov/ttsky26e-almurut2), submitted on 2026-12-01. It does not change any more. A fault found in it is listed here, with the way the bridge firmware, the kernels or the tools work around it.

## 1. The debug port shows one more bit after it is locked

After the write of `0x4c4f434b` to `cr8` that locks the debug port, the port's output shows the bit chosen before the lock for one more clock, since that output is a register. From the next clock on it shows only bit 640, as [asc_soc.sv](https://github.com/toksaitov/ttsky26e-almurut2/blob/main/src/asc_soc.sv) describes.

Workaround: a kernel that keeps secrets in its registers locks the port at its start, before it puts them there.

## 2. The bus has no parity

The bus carries no check over address and data. The status byte of each answer holds a sequence bit, its inverse and a code, so a lost or out-of-step answer is caught and the transfer is tried again, as [bus-protocol-v1.md](bus-protocol-v1.md) tells. A bit flipped on an address or a data wire inside an otherwise valid transfer, though, is not seen: it is a wrong access.

Workaround: the bridge tests the wires at each power-on, before the chip leaves reset, and the monitor's `wires` tests them again. The eight bus wires and ACK must follow a pull up and down, and then each must carry a 1 and a 0 while the bridge drives it alone and pulls the others the other way; REQ, UIO_OE, and on the demo board FRAME and BUS_OFF, must stay low. A failure keeps the chip in reset and names the wire. The disk is checked end to end by the sum of each sector (its 1024 words modulo 2^32) in the register 0xFF0080. The kernel gives the sum of each sector it has read and of each it is about to write; the bridge compares the first with the sum it sent and writes a sector only if its RAM has the second. A write with no sum before it, from a kernel older than the sums, is written unchecked, so that such a kernel still writes its disk. Rach2, xv6, Linux's alm_disk and its loader run a command again while the sums differ, three times in all. `stat` counts the read and write differences, with the time and the sector of the last. The instructions of the boot ROM's program and the CPU's own RAM accesses carry no sum; the test of the wires is the check there.

## 3. A broken keyboard byte can join the next one at a slow clock

The keyboard receiver drops a byte whose clock line stands still for 16384 clocks of the chip in the middle of the byte: 1.31 ms at 12.5 MHz. A keyboard sends its bytes about 2 ms apart, so below about 8.2 MHz a byte broken off in the middle can run into the next one.

Workaround: the keyboard player of the bridge, [bridge-design.md](bridge-design.md#keyboard-player), sends only whole bytes, so this happens only with a keyboard wired straight to the chip, which then runs at 12.5 MHz or faster.
