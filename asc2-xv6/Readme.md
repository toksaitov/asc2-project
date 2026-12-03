xv6 on Alm
==========

This directory contains the kernel of xv6, the teaching system that MIT wrote after Unix Version 6, ported from the x86 to Alm, the instruction set of the Almurut II SoC. It is compiled by TinyCC of [../asc2-tcc/](../asc2-tcc/) and the assembler of [../asc2-assembler/](../asc2-assembler/) and runs on ASC2, the AUCA Simple Computer 2, in the emulator. Every process has its own page tables in the two-level format of the chip. The overview of the whole platform is in [../Readme.md](../Readme.md).

The base is mit-pdos/xv6-public ([https://github.com/mit-pdos/xv6-public](https://github.com/mit-pdos/xv6-public)) at its last commit, `eeb7b41`, under the MIT license in [LICENSE](LICENSE). [README](README) is the file of that tree, with the names of the people who wrote xv6. The files keep the style of xv6: two spaces, the type of a function on a line of its own, `//` comments.

## Building and Running

```bash
make
make size
make probe
```

`make` builds the tools that it needs in their own directories, then `build/xv6.bin`, the kernel as a firmware image, with `build/xv6.elf` beside it, and `build/fs.img`, the disk with the programs. The build needs Make and a C compiler.

`make TOOLCHAIN=gcc` builds the same kernel and programs with the `alm-elf-gcc` of [../asc2-gcc/](../asc2-gcc/) at `-O2`, into `build/gcc`, and links them with libgcc through `ld.lld` and the layouts of [../asc2-llvm/test/link/](../asc2-llvm/test/link/). The assembly files go through `asa` under either compiler. `make TOOLCHAIN=gcc probe` builds and runs the [Probe](#probe) the same way, as `build/gcc/probe.bin`. [../asc2-gcc/test/os/run.sh](../asc2-gcc/test/os/run.sh) builds it anew and runs the probe and `xv6-suite` on it.

`make size` prints how much of the boot ROM and of the RAM the kernel takes: about 41 KB of the 256 KB of the boot ROM, and about 42 KB of RAM for its variables.

`make probe` builds a second kernel that needs no disk and runs it in the emulator; [Probe](#probe) describes it.

The kernel takes all the RAM that the bridge reports. A machine with 8 MB, the most that fits below the boot ROM, has room for the larger programs of xv6, so the runner and the converter that the Makefile uses are the ones for 8 MB, `asc_reftrace_8m` and `asc_elf2fw_8m` of [../asc2-tools/](../asc2-tools/). A run on a disk, with the bytes of `typed.in` typed on the console:

```bash
../asc2-tools/reftrace/asc_reftrace_8m -q -c -n 100000000 -d build/fs.img -i typed.in -o console.out build/xv6.bin
```

`make xv6-suite` in [../asc2-tests/](../asc2-tests/) runs xv6 in this way: it boots to the shell, types commands, boots again from the disk that the commands have changed, and runs `usertests`. [../asc2-tests/Readme.md](../asc2-tests/Readme.md) describes the sessions. The boot takes about 3.6 million instructions; on the simulated chip it makes 3.66 million transactions on the bus, 33 s at the 110000 requests a second of an RP2040.

[fs.mk](fs.mk) makes the disk `build/fs.img` from the files that the Makefile names in `FS_FILES`: the `README` of xv6 and the programs of [user/](user/), which [user/Readme.md](user/Readme.md) describes. The first process execs the file `init` of the disk, and the kernel panics with `init exiting` when the disk has none. [mkfs.c](mkfs.c) refuses a file larger than the largest file of the disk, a name empty or longer than 14 characters, the names `.` and `..`, which the root holds already, two files of one name and files that do not fit; the name is the last part of the path without a leading `_`. It writes the disk to a file `mkfs.XXXXXX` that `mkstemp` makes in the directory of the output, and renames that file to the output when the disk is complete. A run that fails removes the file and leaves the old disk as it was.

The emulator with a screen runs the same image once it is built with 8 MB:

```bash
make -C ../asc2-emulated -B RAM_SIZE=0x800000
../asc2-emulated/asc -d build/fs.img build/xv6.bin
```

## Machine Under the Kernel

[../asc2-emulated/asc.h](../asc2-emulated/asc.h) describes the machine. What the port rests on:

* Page tables in the layout of the x86: 10 bits for the page directory, 10 for the page table, 12 for the byte, and the bits present, writable and user in an entry. `cr3` names the page directory, and a write to it empties the TLB.
* A kernel window. In kernel mode an address from `0x80000000` up is the physical address plus `0x80000000`, with paging on or off, and no page table is asked. In user mode these addresses raise a bus error.
* Traps that write no memory. The chip leaves the address to continue at in `cr1`, the fault address in `cr2`, the flags in `cr4` and the cause in `cr5`, and enters the handler in kernel mode with interrupts off. `iret` goes back.
* Two stack pointers. `sp` is one register in kernel mode and another in user mode; the kernel reads and writes the one of user mode as `cr6`.
* An interrupt controller and a timer on IO ports, and the devices of the bridge in memory: a console, and a disk of 4 KB sectors.

| Addresses | What is there |
| --- | --- |
| `0x00000000`-`0x003fffff` | Nothing, so that a null pointer faults |
| `0x00400000`-`0x7fffffff` | The process: its program, its stack, its heap |
| `0x80000000`-`0x80000fff` | The interrupt vector table, and above it the stack of `main` and of the scheduler |
| `0x80001000`-`_end` | The variables of the kernel |
| `_end`-the end of RAM | The pages that `kalloc` gives out |
| `0x80800000` | The boot ROM with the instructions of the kernel |
| `0x80ff0000` | The registers of the bridge's devices |

## What Was Changed and Why

The kernel above the machine is xv6 as it was: processes, the scheduler, `sleep` and `wakeup`, pipes, the file table, the file system, the log and the buffer cache. The changes are where xv6 met the x86, and one deadlock of xv6 that this machine brings out.

### Boot

* [entry.s](entry.s) takes the place of the boot sector, `bootmain.c` and `entry.S`. The bridge has loaded the kernel before the chip starts, so the first instructions only set the stack pointer, clear the variables without a starting value, and call `main`.
* [main.c](main.c) starts one processor. The code that found and started the others is gone, with the APIC and the tables of the BIOS: `mp.c`, `lapic.c`, `ioapic.c`, `entryother.S`.
* [kalloc.c](kalloc.c) has one `kinit`, which puts the pages from the end of the kernel's variables to the end of RAM on the free list. The x86 needed two steps, because its first page table reached only 4 MB. `main` reads the amount of RAM from the bridge. `kfree` fills a page with junk, as in xv6, but `kinit` does not: on 8 MB that was eight million instructions at every start.

### Traps

* [trapasm.s](trapasm.s) is the one entry for every exception, interrupt and `int`. It pushes the registers and the trap record, which is `struct trapframe` of [alm.h](alm.h), clears the bit of `cr0` that protects the record, and calls `trap`. The x86 pushed the record itself and came in through one of 256 stubs that `vectors.pl` wrote; here the cause holds the number of the vector, so every entry of the vector table names `alltraps`.
* A new process starts at `forkstart`, which calls `forkret` and jumps to `trapret`. On the x86 `forkret` returned to `trapret` through an address that `allocproc` left on the stack; `call` of Alm leaves the return address in the register `lr`.
* [trap.c](trap.c) fills the vector table at the physical address 0 and reads the vector from the cause. The timer is line 0 of the interrupt controller, at its longest period, since a tick costs the kernel about 5000 instructions. The devices of the bridge share line 2, and `bridgeintr` asks the bridge which of them wants service.
* Nothing tells the chip where the kernel stack of a process is. The kernel's `sp` stays at the top of that stack when the process returns to user mode, and is there at its next trap. The task state segment and the other segments of the x86 are gone from [vm.c](vm.c), [proc.h](proc.h) and [mmu.h](mmu.h).
* `panic` prints its line and the call stack and then halts the chip with `0xdead` in `r0`, so a run in the emulator ends there.

### System Calls

A program enters the kernel with `int 0x40`, the `T_SYSCALL` of xv6. The number of the call is in `r0`, and the result comes back in `r0`. The arguments are on the user stack, where TinyCC pushes them: the first one at `0(sp)`, the second at `4(sp)`. The x86 had a return address below them, so `argint` of [syscall.c](syscall.c) added 4; here it does not. A function that makes a call is three instructions:

```asm
fork:
    li 1 r0
    int 0x40
    ret
```

`exec` refuses a file unless its entry is on a multiple of 4 and all four bytes of the instruction there are in a part that may run, among the bytes that the file gives that part: xv6 took any entry, and the process faulted at its first instruction. It starts a program at the entry of its ELF file with `argc` at `0(sp)` and `argv` at `4(sp)`, which is where `main(argc, argv)` looks for them, and with `0xffffffff` in `lr`, so a `main` that returns faults.

The chip refuses a word at an address that is not a multiple of 4, to the kernel as to a program. `fetchint`, `sys_pipe` and `sys_fstat` refuse such a pointer from a program.

### Memory

* [vm.c](vm.c) keeps `walkpgdir`, `mappages` and the functions built on them. `setupkvm` only makes an empty page directory: the kernel window needs no entries, where the x86 mapped the kernel into every page table. `kvmalloc` turns paging on, and the chip's cache of instructions with it.
* `switchuvm` writes `cr3`. xv6 calls it at every switch to a process, and after `growproc` and `exec` have changed the page table in use, which is when the chip must forget its translations.
* A process starts at `0x00400000`, `USERBASE` of [memlayout.h](memlayout.h), where the linker of TinyCC puts a program; on the x86 it started at 0. `copyuvm` and the checks of user pointers in [syscall.c](syscall.c) start there too, and `sbrk` does not shrink a process below it.
* `exec` loads a part of a program that does not start on a page. The linker starts the variables of a program at the place in a page where its file left off, so `loaduvm` reads page by page and begins the first read inside its page.

### Devices

* [bridge.c](bridge.c) is the console and the interrupt line of the bridge, in the place of `uart.c`, `kbd.c` and the screen code of [console.c](console.c). The line editing of xv6 in `consoleintr` is unchanged: Backspace, `ctrl+u`, `ctrl+d`, and `ctrl+p` for the list of processes.
* The kernel takes typed bytes only while a process waits in `consoleread`, and only up to the end of a line. The bridge keeps what is typed at other times, so a line typed ahead is echoed when a program reads it, and a script of many lines does not overrun the 128 bytes of the kernel's input buffer. When the last process that waits there is killed, the kernel stops taking bytes again. xv6 took every byte as it came.
* [picirq.c](picirq.c) and [timer.c](timer.c) drive the interrupt controller and the timer of the chip.
* [ide.c](ide.c) drives the disk of the bridge, and [fs.mk](fs.mk) builds the disk image and checks both.
* [ide.c](ide.c) checks each sector by its sum, which [idesum.s](idesum.s) adds up eight words at a time: the bridge writes a sector only if its RAM has the sum that the driver gives, and compares the sum of a read with the sum of the sector. A command whose sums differ is run again, three times in all.

### Compiler

* TinyCC of ASC2 has no inline assembly. The instructions that C has no words for are functions in [alm.s](alm.s), declared in [alm.h](alm.h): `inb`, `outb`, `cli`, `sti`, the reads and writes of control registers.
* `cprintf` takes its arguments with `stdarg.h`.
* `memset` and `memmove` come from the runtime library of the compiler, where they move whole words. xv6 used the string instructions of the x86.
* [swtch.s](swtch.s) saves the registers that a function must keep: `r4`-`r7`, `fp` and `lr`.
* [initcode.s](initcode.s) must run wherever `userinit` puts it and cannot name its string by an address, so it takes the address from `lr` after a `call` over the string.

### One Processor

* A lock is taken with interrupts off, as before, and never waits: on one processor nobody else can hold it. `acquire` of [spinlock.c](spinlock.c) panics if it finds the lock held.
* The scheduler halts the chip when no process can run, until the next interrupt; the loop of xv6 would fetch the same instructions over the bus without end. `idle` of [alm.s](alm.s) is `sti` and `hlt`. An interrupt that has waited is taken between the two, and `trap` then returns past the `hlt`, so that the chip does not sleep on a wakeup that it already has.

### A Deadlock in the File System

* `iput` of [fs.c](fs.c) reads the count of references first and takes the lock of the inode only when it holds the last one, as xv6 for RISC-V does. xv6 for the x86 took the lock at every call, and two processes could wait for each other without end: one in `create` with the new file locked, at the `iput` of the directory that it has just unlocked, and one in `link` or `unlink` with that directory locked, waiting for the file. It needs a switch of processes between the unlock and the `iput`. The tick here is 65535 instructions, far shorter than on a PC, and `usertests` stopped there in four runs of six.

### A Damaged Log

* `read_head` of [log.c](log.c) refuses a log header that names more blocks than the log holds, with `panic: bad log header`, before the recovery writes anything. xv6 took the count as it found it: a count of 30 installs the first block of the inodes as a block of the log, and a larger one also writes past the array of 30 entries in memory. The entries that `mkfs` leaves are zeros, so the blocks go over block 0.

### Removed

* The boot of the PC: `bootasm.S`, `bootmain.c`, `sign.pl`, `kernel.ld`, `asm.h`.
* The other processors and their interrupt controllers: `mp.c`, `mp.h`, `lapic.c`, `ioapic.c`, `entryother.S`, `date.h`.
* The devices of the PC: `kbd.c`, `kbd.h`, `uart.c`, `memide.c`.
* The tools around the x86 build: the files for Bochs and GDB, `vectors.pl`, the scripts that print the booklet of xv6, the notes `Notes` and `BUGS`, the Promela model of the locks.

## Probe

`make probe` proves the kernel before there is a disk or a shell. It builds `build/probe.bin`: the kernel with [probe/fs.c](probe/fs.c) in place of the file system, the log, the buffer cache and the disk driver. That file serves two files from memory, the console and `init`, which is the program [probe/probe.c](probe/probe.c). Everything else is the kernel of `build/xv6.bin`: the first process, the traps, the system calls, the file table, `fork`, `exec`, the console.

The run types the bytes of [probe/probe.in](probe/probe.in), and the console must show [probe/probe.expect](probe/probe.expect):

* the start line of xv6, `cpu0: starting 0`;
* the typed line as the console echoes it while it is edited, and as the program reads it;
* a child that loads from page 0 and is killed for it;
* a child of `fork` that changes its variables, and its parent with its own unchanged;
* the program after it has changed its variables and run `exec` on itself, with the variables as its file has them and zeros in the others.

The runner stops at the text `probe: done` and prints the number of instructions up to there.

The same program runs on the whole kernel when it is the `init` of a disk, where it makes its console with `mknod`:

```bash
make all build/probe/init build/mkfs
build/mkfs build/probe.img build/probe/init
../asc2-tools/reftrace/asc_reftrace_8m -q -c -u "probe: done" -n 100000000 -d build/probe.img -i probe/probe.in -o console.out build/xv6.bin
```

## Limits

The port keeps three behaviours of xv6 as they are. Each is upstream behaviour, and changing it would redesign xv6 beyond the port.

* A full disk stops the kernel. `balloc` of [fs.c](fs.c) panics with `balloc: out of blocks` when no data block is free, and `ialloc` with `ialloc: no inodes` when no inode is free. Neither returns an error to the system call.
* A system call may read or write the guard page of the stack. [syscall.c](syscall.c) checks only that a user pointer lies between `USERBASE` and the size of the process, as xv6 does on the x86. `exec` puts the guard page below the stack, inside that range, and `clearpteu` of [vm.c](vm.c) clears its user bit. That stops the program, but the chip lets the kernel use a page without the user bit.
* `forktest` passes at the first `fork` that fails, whatever the number of processes made before it. It fails only if 1000 calls succeed.
