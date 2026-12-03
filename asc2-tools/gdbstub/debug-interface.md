The Debug Interface of Alm
==========================

The contract that every debug server of Alm keeps and every debugger relies on: the emulator's server, QEMU's server, kgdb in Linux and Rach2's debug server, read by GDB and LLDB. The protocol is GDB's remote serial protocol.

## Target Description

[target.xml](target.xml) is the description that a server sends for `qXfer:features:read`. Its architecture is `alm`, and it includes three features, kept beside it:

| Feature | File | Registers | Numbers |
|---|---|---|---|
| `org.asc2.alm.core` | [alm-core.xml](alm-core.xml) | `r0`-`r7`, `fp`, `sp`, `lr`, `ip`, `flags` | 0 to 12 |
| `org.asc2.alm.sys` | [alm-sys.xml](alm-sys.xml) | `cr0`-`cr8`, `ksp` | 16 to 24, 25 |
| `org.asc2.alm.dot` | [alm-dot.xml](alm-dot.xml) | `w0`-`w2`, `x0`-`x2` | 32 to 34, 36 to 38 |

* The numbers are the description's `regnum`s and the DWARF numbers of the registers; 0 to 12 are those of `AlmRegisterInfo.td` in `asc2-llvm`.
* `sp` is the stack pointer of the mode in effect: `ksp` in kernel mode, `usp` (`cr6`) in user mode.
* The bits of `flags`, `cr0`, `cr4` and `cr5` are named as in `asc.h`. A dot register is a row of four signed bytes; its low byte is the first cell of the row.
* GDB's [gdb/features/](../../asc2-gdb/gdb/features/), QEMU's [gdb-xml/](../../asc2-qemu/gdb-xml/), Linux's [arch/alm/kernel/gdb-xml/](../../asc2-linux/linux/arch/alm/kernel/gdb-xml/) and Rach2's [sys/debug/gdb-xml/](../../asc2-rach2/sys/debug/gdb-xml/) hold copies of the four files, made by [copy-xml.sh](copy-xml.sh). `copy-xml.sh gdb`, `copy-xml.sh qemu`, `copy-xml.sh linux` or `copy-xml.sh rach2` writes them; `copy-xml.sh --check` with one of the four fails if a copy is missing or differs, and `--check` alone checks the four copies of the platform. `--root DIR` puts or checks the copies under DIR instead of `asc2-gdb`, `asc2-qemu`, `asc2-linux/linux/arch/alm/kernel` or `asc2-rach2` of the platform; DIR is one program's tree, so `--root` needs `gdb`, `qemu`, `linux` or `rach2`. An empty DIR or another DEST is refused with the usage and status 2.

The files are checked against `gdb-target.dtd` of GDB's archive, `gdb-18.1.tar.xz` from the GNU project. The folder of the DTD is on `xmllint`'s path, where the files' `DOCTYPE` finds it. Each `xi:include` declares the `xi` namespace, as the DTD's `xinclude.dtd` fixes it, so a reader without the DTD, such as Python's, expands [target.xml](target.xml) into the three features too. From the platform's folder, with the archive in it:

```sh
tar -xJf gdb-18.1.tar.xz gdb-18.1/gdb/features
F=$PWD/gdb-18.1/gdb/features
cd asc2-tools/gdbstub
xmllint --noout --path $F --xinclude --dtdvalid $F/gdb-target.dtd target.xml
xmllint --noout --path $F --dtdvalid $F/gdb-target.dtd alm-core.xml alm-sys.xml alm-dot.xml
python3 -c 'import sys, xml.etree.ElementTree as ET, xml.etree.ElementInclude as EI
t = ET.parse("target.xml").getroot()
EI.include(t)
names = [f.get("name") for f in t.iter("feature")]
print(*names)
sys.exit(names != ["org.asc2.alm.core", "org.asc2.alm.sys", "org.asc2.alm.dot"])'
```

The last command prints `org.asc2.alm.core org.asc2.alm.sys org.asc2.alm.dot` and exits nonzero unless the features are those three, in that order.

## Registers on the Wire

* `g` and `G` carry the core feature only: 13 registers of 4 bytes, little-endian, 52 bytes, as QEMU's server does by its design.
* The sys and dot registers are read and written one by one with `p` and `P`, by their numbers.
* A debugger's write sets the stored value directly, register by register, in the order of their numbers, as QEMU's server applies a `G`:
    * a register whose value does not change is not written;
    * `sp` writes the stack pointer of the mode in effect when it is written: `ksp` in kernel mode, `usp` (`cr6`) in user mode;
    * `ksp` and `cr6` write the two stored stack pointers;
    * a changed `cr3` empties the TLB, as `mtc` does;
    * `cr7`, which reads 0 and loads a TLB entry when written, and `cr8`, a lock that only closes, refuse writes.
* kgdb and Rach2's server write only the core registers and answer `OK` to a write that they ignore, as "Registers in kgdb" and "Registers in Rach2's Server" say.

## Registers in kgdb

kgdb's registers are those of the interrupted context, from its `pt_regs`:

* the core registers, with `sp` rebuilt from the place of the frame for a trap taken in kernel mode;
* `cr1` (`saved_ip`) and `cr5` (the cause) as saved, and `ksp`;
* the other control registers, read live;
* the dot registers are unavailable.

kgdb writes only the core registers. For a trap taken in kernel mode, `sp` is rebuilt from the place of the frame, and a write that changes it is ignored: Linux's common packet handler answers `OK` to every register write.

## Registers in Rach2's Server

Rach2's server gives the registers of the stopped code from its trap record, `isr_params_t` of `sys/isr.h`:

* the core registers, with `sp` the saved `usp` for a trap taken in user mode, and the address above the record for one taken in kernel mode;
* `cr1` (the saved `ip`), `cr2` (the fault's address), `cr4` (the saved flags), `cr5` (the cause) and `cr6` (`usp`) from the record, and `ksp`, the address above the record;
* `cr0`, `cr3`, `cr7` and `cr8`, read live;
* the dot registers, unavailable: a trap does not save them.

It writes only the core registers, and answers `OK` to a write of another. In kernel mode a write of `sp` is ignored, since the record's place is the stopped code's `sp`. A write of `flags` takes only C, Z, S and O; the mode and the interrupt flag stay the kernel's.

## Breakpoints

* The emulator's server and QEMU's keep breakpoints themselves (`Z0`, `Z1`) and write no memory. A server stops only at the addresses that a debugger set. The word `0x000000ff` that a program executes goes to the program as exception 0, `CPU_EXCPT_INVALID_INSTR`, so the suites run under a server unchanged.
* kgdb writes the breakpoint word, `0x000000ff`, into the kernel's text for a `Z0`.
* Rach2's server writes the same word for a `Z0`, in the kernel's text or in the current program's. The words are in memory only while the kernel runs: the server puts the instructions back at each stop, so a debugger reads them. A breakpoint is kept by the physical address of its word, so one in a program's text stops every process that shares the page, as the children of `fork` do. The server's own code, `sys/debug`, `sys/isr.c` and `sys/isr_handler.s`, takes no breakpoint: `Z0` there answers `E14`, as it does for an address that is not in RAM.
* The kernels' `int 3`, SIGTRAP for a user program in Linux, is not a breakpoint of the debug interface.

## Memory

A debugger's read sees the addresses that the CPU sees in its current mode.

* The emulator's server and QEMU's translate through the TLB's entries, then walk the page table as a hardware refill would, and change nothing: no TLB entry is made and no state changes. RAM and the boot ROM are read; a device's registers and an unmapped address answer an error, so a read never takes a byte from the console.
* A write of the emulator's server or QEMU's that reaches the boot ROM, which no store of the CPU can change, is refused whole: it answers an error and writes none of its bytes.
* kgdb reads through the kernel's own safe accessors, which may fill the TLB as any access of the kernel does.
* Rach2's server takes an address from `KERN_BASE` up as the kernel's, `KERN_BASE` plus the physical address, and a lower one through the page tables of the current process, with no TLB and no fault: a page that the process has not touched yet answers an error. RAM is read and written, the boot ROM only read; a write that reaches the ROM or a device is refused whole with `E14`, as are a read of a device and a read or write when no process runs below `KERN_BASE`.

## Stops

A program's end is a stop, not an exit, so its registers can still be read. The machine stays where it stopped. The emulator's server, and only it, names the stop in its reply:

| Stop | Reply |
|---|---|
| a park (`cpu_is_parked` of `asc.h`) | `T05park:1;` |
| a double fault | `T05dfault:1;` |
| the bound of a server run with `-n`, reached | `T05bound:1;` |

GDB skips the names in a stop reply that it does not know.

QEMU's server is QEMU's own and gives QEMU's stop replies. kgdb and Rach2's server cannot report a double fault: a double fault stops the CPU before any handler of the kernel runs. Rach2's server answers `T05` for a breakpoint, a step and the start of a program that `monitor exec` waits for, and `T02` for Ctrl-C.

## Packets of Each Server

Each server has its own packet contract. The debug matrix, [asc2-gdb/test/matrix.sh](../../asc2-gdb/test/matrix.sh), records what a server does not support.

* The emulator's server starts stopped at reset. It answers `?`, `g`/`G`, `p`/`P`, `m`/`M`/`X`, `c`/`s`, `vCont` with `c` and `s`, `Z0`/`z0`, `Z1`/`z1`, `qSupported`, `qXfer:features:read`, `qAttached`, `k`, `D` and `qRcmd reset`. It refuses watchpoints (`Z2` to `Z4`), and `C` and `S`, whose signal the machine has no use for, with the empty reply. A write of no bytes, GDB's probe for `X`, answers `OK` and changes nothing, the instruction cache included.
* QEMU's server is the one QEMU gives with `-S -gdb`, which adds watchpoints. Its reset is `monitor system_reset`.
* kgdb is the one Linux gives: `g`/`G`, `p`/`P`, `m`/`M`, `c`, `s`, `Z0` by writing the breakpoint word into the kernel's text, and `qXfer:features:read` through the architecture's hook. It has no `vCont` and no reset.
* Rach2's server, in a kernel built with `GDB_SERVER=1`, answers `?`, `g`/`G`, `p`/`P`, `m`/`M`, `c`/`s` with or without an address, `vCont` with `c` and `s`, `Z0`/`z0`, `H`, `qSupported` (`PacketSize=400`), `qXfer:features:read`, `qAttached`, `k`, which halts the machine, `D`, and `qRcmd exec NAME`, which stops the kernel at the first instruction of the next program that it starts from the file NAME and prints the program's entry. It refuses the other breakpoints and the other `qRcmd` commands with the empty reply. A step cannot pass `iret` or `hlt`, and answers `E16` there. The server reads its packets from the console with interrupts off and sends no packet before the debugger's first; while the kernel runs, each byte that the kernel prints goes to the debugger in an `O` packet, and Ctrl-C stops the kernel. After `D` the console is the kernel's again, and no debugger can connect until the next boot.

## Sessions

A session connects with `target remote` in GDB or `gdb-remote` in LLDB and runs the program with `continue`, never `run`. With Rach2's server the session holds the console; [asc2-rach2/Readme.md](../../asc2-rach2/Readme.md) gives the sessions on the emulator, in QEMU and on a board.
