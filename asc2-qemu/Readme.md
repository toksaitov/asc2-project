Alm in QEMU
===========

This directory contains the Alm port of QEMU, the machine emulator: the machine `qemu-system-alm -M asc2`, which runs a firmware image on the Almurut II SoC with its RAM, boot ROM and devices, and the user mode `qemu-alm`, which runs one program of Linux. Alm is the instruction set of the Almurut II SoC, the chip of ASC2, the AUCA Simple Computer 2. With this port QEMU 11.1.4 boots Rach2, xv6 and Linux, runs the programs of musl and BusyBox in user mode, and serves GDB and LLDB. It translates Alm into the instructions of the host and runs xv6's `usertests` 9 times and a neural network 27 times as fast as the emulator, and in its lockstep mode a run is the emulator's to the instruction. The overview of the whole platform is in [../Readme.md](../Readme.md).

QEMU is 140 MB of compressed sources, so the directory holds only what is ours. The build takes the rest from the release of QEMU.

* [Makefile](Makefile): downloads QEMU 11.1.4, checks it, unpacks it, adds the files below and builds the two programs into `build/obj/`.
* [deps.mk](deps.mk): builds glib and pixman from their release archives when the computer lacks them.
* [windows-arm64.patch](windows-arm64.patch): QEMU's own change for Windows on Arm64, whose mingw-w64 no longer has `__mingw_setjmp`; MSYS2 applies the same to its QEMU.
* [alm-qemu.patch](alm-qemu.patch): the changes to the files of QEMU that all of its targets share: the lists of targets, devices and system calls, `-m` of any multiple of 4 KB, the resume of the machine after a detach, and for the user mode the place of the stack, the rights of its pages and the thread pointer.
* [target/alm/](target/alm/): the CPU: its state and reset, the translator of the instructions, the exceptions, the paging, the system registers, the AI accelerator and the registers of the debug interface.
* [hw/alm/asc2.c](hw/alm/asc2.c): the machine `asc2`: the memory map of `asc_t` of [../asc2-emulated/asc.h](../asc2-emulated/asc.h), the loader of an asb2 image, the reset, the input of a run as `asc_reftrace` takes it, and the end of a run.
* [hw/intc/alm_pic.c](hw/intc/alm_pic.c), [hw/timer/alm_pit.c](hw/timer/alm_pit.c), [hw/input/alm_kbdc.c](hw/input/alm_kbdc.c) and [hw/misc/alm_bridge.c](hw/misc/alm_bridge.c), with their headers in [include/hw/](include/hw/): the devices of the SoC, as `pic_t`, `pit_t`, `kbdc_t` and `rp_t` of [asc.h](../asc2-emulated/asc.h) have them: the interrupt controller, the timer, the keyboard controller and the bridge with its console, disk, button and clock. [hw/misc/alm_screen.c](hw/misc/alm_screen.c) is the bridge's screen.
* [linux-user/alm/](linux-user/alm/): the user mode: the loader's questions about an Alm ELF, the system calls and the signals.
* [examples/](examples/): `hello` in Alm's assembly and in C, for the user mode.
* [binfmt/qemu-alm.conf](binfmt/qemu-alm.conf): the rule of `binfmt_misc` with which Linux runs an Alm ELF through `qemu-alm`.
* [configs/](configs/): the two targets, `alm-softmmu` and `alm-linux-user`, and the devices of the first.
* [gdb-xml/](gdb-xml/): the target description of the debug interface, copies of [../asc2-tools/gdbstub/](../asc2-tools/gdbstub/) made by its `copy-xml.sh qemu`.
* [test/](test/): the checks of the machine, of the debug interface and of the AI accelerator, the runner of the assembly programs against the emulator, and in [test/user/](test/user/) the checks of the user mode.

The directories [target/](target/), [hw/](hw/), [include/](include/), [linux-user/](linux-user/) and [configs/](configs/) repeat the layout of QEMU's own tree: a file there has the path that it has in QEMU. Our files are under the GNU General Public License, version 2 or later, as QEMU is.

## Building

```bash
make
```

The build needs Make, a C compiler, Python 3 with `venv`, Ninja, `pkg-config`, glib 2.66 and pixman 0.21.8 or later, `curl`, `tar` with xz, `patch`, and `shasum` or `sha256sum`. It uses ccache when the computer has it.

* The archive `qemu-11.1.4.tar.xz` comes from download.qemu.org, 140 MB, into `build/dist/`. The build checks it against its SHA-256.
* The sources are unpacked into `build/qemu-11.1.4/`, and [alm-qemu.patch](alm-qemu.patch) and [windows-arm64.patch](windows-arm64.patch) are applied to them.
* [configs/](configs/), [hw/](hw/), [include/](include/), [linux-user/](linux-user/) and [target/](target/) are copied over the unpacked tree, and [gdb-xml/](gdb-xml/) into its `gdbstub/gdb-xml/`. This step runs on every `make`, so a changed file reaches the build.
* `configure` sets up the build in `build/obj/` with the targets of Alm alone, and Ninja compiles `qemu-system-alm` and, on Linux, `qemu-alm` with 4 jobs. The user mode hands the system calls of its program to the kernel of the host, so no other host builds it. `make JOBS=8` changes the number. A change of the Makefile configures QEMU again in an empty `build/obj/`.
* `make install PREFIX=directory` copies the programs into `bin/` of the directory and the keyboard layouts that `-k` names into its `share/qemu/keymaps/`. A program finds the layouts from the place of its own file, so the directory may be moved. `HOST_FLAGS` adds options to those of `configure`.

When `pkg-config` finds no glib or pixman new enough, [deps.mk](deps.mk) builds them first, and `make BUILD_DEPS=yes` does it even when the computer has its own:

* The archives `glib-2.88.0.tar.xz` from download.gnome.org and `pixman-0.46.4.tar.xz` from cairographics.org come into `build/dist/`, each checked against its SHA-256.
* Meson is installed from the wheel in QEMU's archive into a virtual environment of Python in `build/deps/venv/`, so the computer needs no Meson of its own.
* Each library is unpacked into `build/deps/src/`, compiled in `build/deps/obj/` and installed into `build/deps/`. QEMU's `configure` takes them from there, and the programs find them by their build-directory rpath. Keep that directory for a source build with local shared libraries. The SDK links these libraries statically on Linux and collects the required DLLs on Windows.
* glib takes pcre2, libffi and zlib from the computer. Meson runs with `--wrap-mode=nodownload`, so a missing one stops the build with its name instead of a download from outside the projects' own releases.

`make clean` removes everything in `build/` but the archives. Run it before a build with another `BUILD_DEPS`, which does not configure QEMU again by itself.

With its 4 jobs, the first build takes 1 minute 20 seconds on a computer with 32 threads; with the object files in ccache, the same build takes 25 seconds. `make DIST=directory`, or `DIST` in the environment, takes the archives from a directory that holds them already, and ccache keeps its cache where `CCACHE_DIR` says, so several clones on one computer can share both.

## Running a Program

The machine runs an asb2 image of `asa`, as the emulator `asc` does:

```bash
../asc2-assembler/asa program.s program.bin
build/obj/qemu-system-alm -M asc2 -nographic -bios program.bin
```

* The text of the image goes to the boot ROM at 0x00800000, its data to RAM at 0x00001000 after the vector table, and the CPU starts at 0x80800000, the boot ROM through the high mirror. A system reset loads the image again, keeps the rest of RAM and starts a new run.
* `-m` sets the RAM, 192 KB by default, from 8 KB to 8 MB in steps of 4 KB. The machine refuses any other size, and an image whose header is bad or whose sections do not fit.
* The console of the bridge is QEMU's first serial port. `-nographic` puts it on the terminal, with the monitor behind Ctrl-A C; `-serial file:FILE` writes what it prints to FILE.
* `-drive file=DISK,format=raw` gives the bridge its disk, the 4 KB sectors of DISK. A write command writes its sector to the file, as `asc` writes its disk.
* The screen of the bridge, 128 by 64 pixels, is a window of QEMU's display. The keys pressed in the window reach the keyboard controller in scan code set 2, a byte each 880 us, as a PS/2 keyboard sends them, including the eight-byte make sequence of Pause with no release; so do those of the monitor's `sendkey` and QMP's `input-send-event`.
* `qom-set /machine/bridge button true` in the monitor presses the button of the bridge, and `false` releases it.
* `-S` stops the CPU before its first instruction, for the monitor or for GDB on `-gdb`. The debug interface gives the registers in the order of [gdb-xml/](gdb-xml/): the core registers, the system registers and the rows of the AI accelerator. A write of a control register that would store the value it holds is skipped, so giving back an unchanged `cr3` keeps the TLB.
* While a debugger is attached, the end of a run stops the machine for it, with a `T05` stop reply, instead of ending QEMU, so the registers and memory can be read as the run left them; `monitor system_reset` starts a new run. Until then the machine keeps the run's status: a continue or a step stops again with `T05`, and a detach ends QEMU with the status. After a detach the machine resumes only once the debugger has acknowledged the reply, or closed the connection, so that QEMU never ends before the debugger has written its last byte: a write to a Unix socket that QEMU has closed kills GDB with SIGPIPE. With no debugger, QEMU exits with the run's status.

The options of the machine follow `-M asc2,`:

* `dirty-ram=on` fills RAM outside the data with 0xff, as `asc_reftrace -r`.
* `max-retired=N` ends the run after N retired instructions, 100000 by default, 0 for no limit.
* `until=TEXT` ends the run once the console prints TEXT, when the store of its last byte retires. Cannot be changed after startup.
* `end-file=FILE` writes the row of the last retired instruction to FILE at the end of the run, as the last row of the trace of `asc_reftrace`. In lockstep the machine sees every instruction retire. Outside it, the option makes the translator give the machine the row of every instruction as it completes, without changing the blocks or the devices' timing, so the row is exact there too; the rows slow such a run. A run that retired nothing leaves FILE empty, and a FILE that cannot be opened or written ends the run with 2.
* `lockstep=on` runs one instruction per block of translated code, with a turn of the devices after each.
* `input=FILE` gives the console the bytes of FILE, as `asc_reftrace -i`.
* `prompt=TEXT` holds each next line of `input` until the console prints TEXT, as `asc_reftrace -p`. Cannot be changed after startup.
* `events=FILE` presses the keys and the button of FILE, each after the number of retired instructions that the file gives, as `asc_reftrace -e`.
* `screen-file=FILE` writes what the screen shows at the end of the run to FILE, the number of frames and a row of `#` and `.` for each row of pixels, as `asc_reftrace -f`.
* `trace=PATH` writes the retirement trace in lockstep ([target/alm/retire_trace.c](target/alm/retire_trace.c)) to PATH: the CSV header of `asc_reftrace`, one row after each retired instruction before the devices step, and a trailing `retired N` line when `until` is set. Refused without `lockstep=on`.

In lockstep the devices step once a turn, as `dev_step` of [asc.h](../asc2-emulated/asc.h) steps them, so a run is the emulator's to the instruction. Otherwise they keep QEMU's virtual clock as the board keeps time: the timer steps every 20.48 us, the bridge's clock counts microseconds, and a disk command and a frame take the time of their steps at the bridge's 8 us a step. `-icount shift=10,sleep=off` makes that clock follow the retired instructions, at 1.024 us each, so that a run repeats. A run ends with the status of `asc_reftrace`: 0 when the program parks the CPU with 0x600d in `r0` or the console prints the text of `until`, 1 when it parks the CPU with another value in `r0`, 2 for a bad command line or image, 3 for a double fault, and 4 when it retires `max-retired` instructions, parks the CPU with 0x600d before the console prints the text of `until`, or, in lockstep, waits halted for 70000 turns with no interrupt to wake it.

## User Mode

`qemu-alm` runs one program of Linux for Alm on a Linux computer, with no kernel and no machine: the CPU runs the program, and its system calls become the computer's own, as `qemu-riscv64` and `qemu-aarch64` do for their machines. It runs on Linux only, as all of QEMU's user mode does; elsewhere, in WSL 2 or a Linux container. The program sees the kernel with the MMU of [../asc2-linux](../asc2-linux) with its C library, the musl of [../asc2-musl](../asc2-musl):

* The loader takes a 32-bit little-endian ELF of the machine `EM_ALM`, 0xA5C2. The program has the addresses below 0x70000000, the kernel's `TASK_SIZE`, and its stack ends there. It starts in user mode with `argc`, `argv`, the environment and the auxiliary vector on the stack, as the kernel lays them out.
* A system call is `int 0x80` with the number in `r7`, the arguments in `r0` to `r5` and the result in `r0`; every other register keeps its value. The numbers are those of the kernel's `scripts/syscall.tbl`, of which [linux-user/alm/syscall.tbl](linux-user/alm/syscall.tbl) is a copy: the calls of every 32-bit machine with 64-bit times and file offsets, and the three of Alm, `set_thread_area` (244) and `get_thread_area` (245), whose thread pointer belongs to each thread, and `atomic_cmpxchg_32` (246), which compares and stores a word in one step of the computer, for every thread and every process that shares the page, and returns the word whatever its value. The operand of the `int` is the one that the CPU gives in the cause, where the kernel takes it, and not the word in memory, which another thread or process may have changed since.
* Alm cannot write or run a page that it may not read, so a page with any right may be read and run, as the kernel maps it: one that `mmap` or `mprotect` makes write-only or exec-only, the stack and an alternate signal stack among them. A page with no right may not be read.
* A signal handler gets the frame of the kernel's [arch/alm/kernel/signal.c](../asc2-linux/linux/arch/alm/kernel/signal.c): the registers, the mask, the mark and the registers of the AI accelerator, and the two instructions of `rt_sigreturn` on the stack, where `lr` points.
* The array is the program's from its first instruction on it, as the kernel gives it; a handler may use it, and `rt_sigreturn` gives the program its own back.
* An invalid word gives SIGILL, `int 3` SIGTRAP, a misaligned access SIGBUS, an address with no page SIGSEGV, the addresses of the kernel from 0x70000000 on among them, a page past the end of its file SIGBUS, and a system instruction, which a program may not run, SIGILL, as [traps.c](../asc2-linux/linux/arch/alm/kernel/traps.c) and [fault.c](../asc2-linux/linux/arch/alm/mm/fault.c) of the kernel give them. A load or a store that faults raises no exception of the CPU in the user mode, which has no address translation and no bus: QEMU gives the signal of the computer's own fault.

The two examples are built with the `clang` and `ld.lld` of [../asc2-llvm](../asc2-llvm), the second with musl, and the C one is the same file that the computer builds for itself:

```bash
make -C examples run
build/obj/qemu-alm examples/build/hello-asm
build/obj/qemu-alm examples/build/hello-c
cc -o examples/build/hello examples/hello.c && examples/build/hello
```

Each prints `hello` and ends with status 0. `qemu-alm -g 1234 program` stops the program before its first instruction and waits for GDB or LLDB on the port 1234; `-strace` prints each system call.

A program that starts another by its path, as a shell does, asks the computer to run an Alm ELF, which it can only through the rule of [binfmt/qemu-alm.conf](binfmt/qemu-alm.conf): an ELF of 32 bits, little-endian, of the type `EXEC` or `DYN` and the machine 0xA5C2 goes to `/usr/local/bin/qemu-alm`. With root, once per boot:

```bash
sudo cp build/obj/qemu-alm /usr/local/bin/ && sudo sh -c 'cat binfmt/qemu-alm.conf > /proc/sys/fs/binfmt_misc/register'
```

After that `./examples/build/hello-c` runs by itself. The checks below need no root: they start each program through a launcher, a script that runs `qemu-alm` on the program and gives it the launcher's path as its name.

## The Translator

[target/alm/insn.decode](target/alm/insn.decode) describes the encoding of every instruction of [../asc2-emulated/asc.h](../asc2-emulated/asc.h), and QEMU's `decodetree` makes a decoder of it. The decoder calls a function of [target/alm/translate.c](target/alm/translate.c) for each instruction, which writes the instruction as TCG code, as `cpu_step` of [asc.h](../asc2-emulated/asc.h) runs it:

* A word with an undefined opcode, a field that should be zero and is not, or a register number of 13 or above raises the invalid instruction exception, and a privileged instruction in user mode the privileged instruction exception, both before the instruction does anything.
* The instructions of user programs are TCG. Each one that changes C, Z, S and O computes all four from its result, as [asc.h](../asc2-emulated/asc.h) does; the moves, loads, stores, `mul`, `popcnt` and a shift by zero keep them.
* The system instructions and those of the AI accelerator call the helpers of [target/alm/sys_helper.c](target/alm/sys_helper.c) and [target/alm/dot_helper.c](target/alm/dot_helper.c).
* A block of translated code stays in one page and ends at a jump, at `sti`, `iret`, `outb` and a write to a control register, after which an interrupt or another mode may come.
* Outside lockstep a block adds its instructions to the count of retired instructions where it ends, and a fault adds those before the faulting one, so the count is exact when the program parks. A block holds no more instructions than remain before the bound of `max-retired`: one that would leaves before its first instruction and is translated again with those that remain. The bound is checked at the end of a block, and the run stops there with the registers of the bound's instruction, as `asc_reftrace` stops; no instruction after the bound runs or faults.
* QEMU makes every access to a device the last instruction of its block. So the store that completes the text of `until` ends its block, and outside lockstep the run ends when it retires, with its row.
* In lockstep a block holds one instruction. Its fetch goes through the tags of the instruction cache first, and after it retires the machine writes its row and the devices take their turn.

## Exceptions and Memory

[target/alm/excp_helper.c](target/alm/excp_helper.c), [target/alm/mmu_helper.c](target/alm/mmu_helper.c) and [target/alm/sys_helper.c](target/alm/sys_helper.c) hold the system side of the CPU, as [asc.h](../asc2-emulated/asc.h) has it:

* An exception leaves its instruction undone. `saved_ip` takes its address, `cause` the vector and its bits, and the handler runs in kernel mode with I clear and T set, from the vector table at physical 0. `int` retires with the handler as its jump target, and `iret` takes `ip` and the flags back and clears T. A trap while T is set is a double fault. In lockstep a fault is a turn of its own.
* An interrupt is taken at the boundary of an instruction when I is set and T is clear; the machine's `interrupt` hook names the vector that the PIC delivers. In lockstep the PIC delivers it at the turn after the instruction, as [asc.h](../asc2-emulated/asc.h) does. A halted CPU wakes to the interrupt and resumes after its `hlt`.
* A port that no device answers reads 0 and ignores a write.
* Kernel mode and user mode have a page index of QEMU each, so a page translated for one mode never serves the other, and `sp` names `ksp` or `usp` by the U flag.
* With paging off, an address below 0x80000000 is physical. The kernel window maps 0x80000000 and up onto physical memory from 0 in kernel mode and is a bus error in user mode. With paging on, an address goes through the 8 entries of the CPU's TLB. A miss is refilled from the two levels of the page table, with the rights that both give, or raises `TLB_MISS` when S of `cr0` is set, and the kernel loads the entry through `cr7`.
* QEMU's TLB holds only pages that the CPU's TLB holds. A refill that replaces an entry, a load through `cr7`, a write to `cr3` and a change of P or S in `cr0` drop the pages they affect from QEMU's TLB, so the next access there is translated as the CPU translates it. A load or a store that takes the entry of the page its own code runs from ends its block; the instruction runs again alone when more of the block follows it, and the next fetch refills the page, as the CPU's fetch does.
* In lockstep QEMU keeps the tags of the instruction cache as [asc.h](../asc2-emulated/asc.h) fills and empties them, and each fetch goes through them before its instruction runs. A fetch that the cache serves translates nothing and runs from the physical page that its line was filled from, which QEMU's TLB may then hold for fetches alone; any other fetch is translated as the CPU translates it and takes its place in the cache.
* A write to the boot ROM, a fetch from the device registers and a user access to a device page other than the screen's are bus errors with the answer of [asc.h](../asc2-emulated/asc.h) in the cause, and so is an access that no device answers. A load, a store or a fetch at an address that is not a multiple of its size raises the misaligned exception before the address is translated.
* QEMU's monitor and gdbstub read memory through the CPU's TLB, then through the page table as a refill reads it, and change neither. They read RAM, the boot ROM and the high page alone: an address that leads to a device's registers answers an error, as one with no translation does, so a read never changes a device. A read or a write of physical memory, by the monitor's `xp` or in the gdbstub's physical mode (`Qqemu.PhyMemMode:1`), is marked as a debugger's, which the bridge refuses. QEMU lets such an access write a ROM, so the gdbstub refuses a write that reaches the boot ROM, which no store of the CPU writes: it finds the place of every byte of the write, through the CPU or in physical mode, before it writes any, and refuses the whole write when one byte lies in the ROM or, through the CPU, has no translation or leads to a device, as `asc_gdb` does. Through the CPU it then writes each byte at the place found for it, so a write whose first bytes change the page table moves none of its later bytes.

## Checking

From `asc2-qemu/`:

```bash
make check
```

It builds QEMU and the assembler and runs each check of [test/Makefile](test/Makefile); `make -C test NAME` runs one. The machine's checks are [test/machine.sh](test/machine.sh), most on the image of [test/load.s](test/load.s):

* `image` loads the image with `-S` and reads through the monitor the boot ROM, the data, the high page up to its last word at 0xfffff3fc, the refusal of 0xfffff400, and the reset state of the CPU: `ip`, the flags, `cr0`, the debug lock and the AI accelerator.
* `dirty-ram` reads RAM around the data with `dirty-ram=on`.
* `ram-size` starts the machine with `-m` of 8 KB, 12 KB, 4092 KB and 8 MB, and sees it refuse 4 KB, 10 KB, 8196 KB and 12 MB; it sees 12 KB taken exactly by `asc2` and rounded to 16 KB by `-M none`.
* `bad-image` sees the machine refuse a short header, a wrong magic number, sections too big for the ROM and for RAM, a file shorter than its header says, and a missing file.
* `debug` drives the machine over GDB's remote protocol with [test/debug.py](test/debug.py), in normal and in lockstep mode, with 8 MB of RAM, which end where the boot ROM begins: `target.xml` and the 52 bytes of `g`; a distinct value through `P` and `p` in every register of the description, and the rows of the AI accelerator as `info registers` prints them; the numbers between them; `cr7`, with the TLB the same before and after its write; `cr8`, which the lock key `0x4c4f434b` leaves open; `sp` as `ksp` and `usp`; a pattern at physical 0xfffff3fc and the refusal of 0xfffff400; in physical mode and through the kernel window, the refusal of a write of the first word of the boot ROM, which keeps the word, and of a write from the last two bytes of RAM into the ROM, which keeps the bytes of RAM; with the byte Z waiting in the console's input, the refusal of a read and a write of the console's data at physical 0xff0014 and of its `xp`, with nothing printed on the console, after which the program reads the byte into `r4`; a system reset that loads the data and `ip` again and keeps free RAM; the run to the park, where it reads `ip`, `r0` and `r4`; `cr3` written back unchanged, which keeps the TLB, and changed, which empties it; a second run after a reset, and a continue after its end, which stops at the park again; and a run that ends with the failure status 1, after which a detach ends QEMU with 1.
* `bound` runs an image of one `hlt` with `max-retired=1` and sees the park end the run with the status and the end row of `asc_reftrace -n 1`, and images of a `li` followed by an invalid word, a `hlt`, another `li`, a load from an address that is not a multiple of 4 and an `int`, which see the run end with 4 at the bound, before any of them, and a loop of four instructions whose block QEMU translated at its first turn, which the bound of 1002 stops after the second instruction of a turn. Each runs again with a debugger attached, which must read at the end the registers of the end row, `cr2` among them, and whose detach ends QEMU with the same status.
* `until` runs [test/until.s](test/until.s), which prints `ok` and then counts for ever, with `until=ok`, and sees the run end with 0 and the end row of `asc_reftrace -u ok`, the row of the store of the `k`.
* `end-file` sees an empty end file for a run that double faults before any instruction retires, the row of the one instruction that retired before a double fault, in both modes, and status 2 for an end file in a missing directory and on `/dev/full`.
* `hlt-irq` runs [test/hlt-irq.s](test/hlt-irq.s) in lockstep. The timer requests an interrupt in the step of a `hlt`, after the `hlt` has retired; the CPU must take it at that boundary, with no turn of the devices before the handler, whose first instruction finds the counter just reloaded. The run must end with the status and the end row of `asc_reftrace`.
* `hlt-key` runs [test/hlt-key.s](test/hlt-key.s) in normal and in lockstep mode with the timer masked and a recorded key due on the retiring `hlt`; the CPU must wake on the key, read its scancode and park with the status and the end row of `asc_reftrace`.
* `last-step` drives the machine over GDB's remote protocol with [test/last-step.py](test/last-step.py) in lockstep: a button-down event due on a parking `hlt` leaves `/machine/bridge`'s `button` property `true`, and [test/until-irq.s](test/until-irq.s) with a timer expiry on the store of the last byte of `until=ok` stops with `ip` at the timer handler, `cr1` at the instruction after the store, `cr5` equal to 8, and `end-file` matching `asc_reftrace -u ok`. The same image with `until` unset and `max-retired` equal to the count of that run, so that the bound falls on the store, stops with the same registers, ends with 4 after the detach, and its `end-file` matches `asc_reftrace -n` with that count.
* `freeze-props` checks with [test/freeze-props.py](test/freeze-props.py) over QMP that `qom-set` refuses changes to `/machine`'s `until` and `prompt` properties after startup, both when set on the command line and when unset, and leaves `qom-get` unchanged.
* `max-event` runs an infinite loop with `max-retired=10` and an event at `UINT64_MAX` (and `UINT64_MAX - 1`) in normal and in lockstep mode, and sees the run stop at the bound with status 4.
* `kbd-pause` runs [test/kbd-pause.s](test/kbd-pause.s) with [test/kbd-pause.py](test/kbd-pause.py), injects Pause down, Pause up and `a` down through QMP's `input-send-event`, and sees the console print `e1 14 77 e1 f0 14 f0 77 1c`. It runs with `-icount shift=0,sleep=off`, a clock that counts instructions and skips a `hlt` to the next timer, so the handler reads each byte before the next one ends on the wire, however the host schedules QEMU.
* `smoke` runs [test/smoke.s](test/smoke.s), in normal and in lockstep mode. Its text reads the string of its data and prints it on the console, and the console must print that string.
* `linux-mmu` builds the stand-in firmware of the memory code of the Linux port with `make mmu-check` of [../asc2-linux](../asc2-linux), which checks it in `asc_reftrace_8m`, and runs it in 8 MB of RAM in both modes. Its console must print [../asc2-linux/test/mmu/checks.expect](../asc2-linux/test/mmu/checks.expect).
* `gdb-xml` runs `copy-xml.sh --check qemu`, which fails when [gdb-xml/](gdb-xml/) differs from [../asc2-tools/gdbstub/](../asc2-tools/gdbstub/).
* `dot` builds [test/dot/dot.c](test/dot/dot.c) on the host with [target/alm/dot_helper.c](target/alm/dot_helper.c) and stand-ins for the headers of QEMU, and compares each helper of the AI accelerator with its function of [asc.h](../asc2-emulated/asc.h) on 1000000 random operand sets: the registers and the array after it, and the use mark that the six instructions on the array set. It needs no build of QEMU and ends with `dot: passed`.
* `trace-check` runs [test/trace/check.sh](test/trace/check.sh) and `sh test/trace.sh smoke`: it checks `trace=PATH` (refused without `lockstep=on`, and matching `asc_reftrace -u` with `retired N`), verifies that [test/trace/compare.c](test/trace/compare.c) rejects empty, truncated, bad-header, differing-row and mismatched-status streams, and compares [test/trace/smoke.s](test/trace/smoke.s) (fault, `int`, timer interrupt, keyboard event and `hlt`) over pipes against `asc_reftrace`.
* `make -C test trace` runs [test/trace.sh](test/trace.sh), which streams the lockstep trace of `qemu-system-alm` and `asc_reftrace` through pipes into [test/trace/compare.c](test/trace/compare.c) without writing a trace to disk, checking [test/trace/smoke.s](test/trace/smoke.s), every applicable program of [asm.list](test/asm.list), [../asc2-tests/c](../asc2-tests/c), Rach2's seven kernel sessions (each machine on its own copy of the disk), and the boot of Linux with the MMU to its prompt. Before the comparison it runs the make that owns each tool and image, so a changed source is never compared in an old image. `-l LIST` takes another manifest of the asm programs; a group it does not know, a manifest with a row of a group that [asm.sh](test/asm.sh) does not know, and an asm group with no programs are refused before anything runs.

The assembly programs of [../asc2-tests/asm](../asc2-tests/asm) run with [test/asm.sh](test/asm.sh). [test/asm.list](test/asm.list) puts each program in the group of the task that proves it, with its RAM, its end (a park or a double fault), its console input, disk and keyboard events, and whether its normal-mode run depends on elapsed device time (`timed`), and names the programs that do not apply to QEMU with the reason. `sh test/asm.sh GROUP...` runs each program of the groups in normal and in lockstep mode and compares the run with that of `asc_reftrace`: the exit status, the first line on the standard error with the program's `.stop` file where it has one, which pins the trap record of a double fault, the `end-file` row with the last row of the reference, the console with its `-o`, the `screen-file` with its `-f`, and the disk at the end with its `-s`. The row is compared in lockstep, and in normal mode for every program not marked `timed`, including `cpu_privilege`, `cpu_bus_error` and `mmu_fault`. The programs check their own memory, so RAM is not compared. `-l LIST` takes another manifest. A manifest with a row of a group or timing value that [asm.sh](test/asm.sh) does not know, a group with no programs and an empty group are refused before any program runs.

* `asm-list` runs [test/asm-list.sh](test/asm-list.sh), which sees [asm.sh](test/asm.sh) refuse a copy of [asm.list](test/asm.list) with a misspelled group, one whose accelerator group is empty, one with an invalid timing value, and the empty group `''`, and sees [trace.sh](test/trace.sh) refuse the first two, the empty group and a misspelled group of its own.

* `asm-user` runs the user group: the programs with no interrupt, device, paging or array.
* `asm-system` runs the system group: exceptions, `int`, `iret`, the modes, paging and the TLB.
* `asm-accelerator` runs the accelerator group: the instructions of the AI accelerator, the saturations and `dot4`.
* `asm-devices` runs the devices group: the interrupts of the timer and the keyboard, the console, the disk, the screen and the button of the bridge, and the faults of the modes and the bus. In normal mode its `timed` programs run with `-icount shift=10,sleep=off`, while `cpu_privilege`, `cpu_bus_error` and `mmu_fault` compare their normal-mode end rows against `asc_reftrace`. `cpu_irq_kbd` runs in lockstep alone: it counts on 64 steps of the timer in 720 instructions, which the timer of [asc.h](../asc2-emulated/asc.h) takes and the board's, at 20.48 us a step, does not.
* `mmu` runs [test/mmu/run.sh](test/mmu/run.sh). Its programs check QEMU's translations against the TLB, each in normal and in lockstep mode against `asc_reftrace`: in [tlb_evict.s](test/mmu/tlb_evict.s) a ninth page takes the place of the first, in [code_evict.s](test/mmu/code_evict.s) loads take the entry of the page that their code runs from, and in [code_remap.s](test/mmu/code_remap.s) a running page of code takes another physical page, through `cr3` and through `cr7`, and in [cache_evict.s](test/mmu/cache_evict.s), in lockstep alone, a load takes the entry of the code's page while the instruction cache holds the code, and the store after it must find the TLB as the emulator's, with the cause of its page fault in `cr5`. Then [debug.py](test/mmu/debug.py) stops [debug_soft.s](test/mmu/debug_soft.s) at a breakpoint over QEMU's gdbstub, with the protocol of [../asc2-tools/gdbstub/rsp-check.py](../asc2-tools/gdbstub/rsp-check.py), reads a page that is mapped and not in the TLB, one that is not mapped, and the registers of the bridge through the TLB, the page table and the kernel window, which must each answer an error. It then writes 8 bytes across the pages 0x7fe000 and 0x7ff000, where the first page maps the page table and the first word of the write is the entry of the second page: a write that remaps the second page must put its second word in the page that the second page named when the write began, and one that unmaps it must be written whole. Last it lets the program end as it ends with no reads.

`make -C test user` runs the checks of the user mode, [test/user/user.sh](test/user/user.sh), which `make check` runs too, and `make -C test/user kernel` runs the same programs in the kernel with the MMU on `asc_reftrace_8m`, which takes a minute:

* `syscall-tbl`: [linux-user/alm/syscall.tbl](linux-user/alm/syscall.tbl) is the kernel's table with [syscalls.patch](../asc2-linux/patches/syscalls.patch) applied.
* `examples`: both examples print `hello` and end with status 0, started with no `-cpu`.
* `musl`: the test programs of [../asc2-musl/test/](../asc2-musl/test/) print their `.expect` files.
* `busybox`: [test/user/busybox.sh](test/user/busybox.sh), files, text, pipes and the shell, run by the BusyBox of the kernel's root, prints [test/user/busybox.expect](test/user/busybox.expect). Every command of BusyBox on the `PATH` is a launcher.
* `array`: `/mnt/array` of [../asc2-tests/linux-mmu](../asc2-tests/linux-mmu), started through a launcher so that its own `execl(argv[0])` runs under `qemu-alm`, prints the lines of that suite's session.
* `signals`: [test/user/signals.c](test/user/signals.c) prints [test/user/signals.expect](test/user/signals.expect): handlers for SIGSEGV, on the stack and on an alternate one and in the kernel's window, SIGILL, SIGTRAP, SIGBUS and SIGBUS past the end of a file that return through `rt_sigreturn`, handlers that use the array and the mark of the array in the frame of the next signal, and an `int` that another process rewrites, which gives no signal.
* `tls`: [test/user/tls.c](test/user/tls.c) prints [test/user/tls.expect](test/user/tls.expect): the thread pointer of the program and of a thread, and `atomic_cmpxchg_32` with a matching and a different old value, with bad words, with the words -512 to -514, which are the codes of a call made again, and in two processes that share the word.
* `mmap`: [test/user/mmap.c](test/user/mmap.c) prints [test/user/mmap.expect](test/user/mmap.expect): pages that `mmap` and `mprotect` make write-only or exec-only are read by `write()` and run code, and pages with no right are not.
* `binfmt`: [test/user/binfmt.py](test/user/binfmt.py) sees the rule take the ELFs that `ld.lld` links for Alm, and refuse their object files, programs of the computer, and copies of the ELFs with another class, byte order, version, type or machine.
* `kernel`: [busybox.sh](test/user/busybox.sh), `signals`, `tls`, `mmap` and `/mnt/array` print the same lines in a session of the kernel, from the disk of [../asc2-tests/linux-mmu](../asc2-tests/linux-mmu). The `.expect` files are that session's output.

```text
machine.sh: image: passed
machine.sh: dirty-ram: passed
machine.sh: ram-size: passed
machine.sh: bad-image: passed
machine.sh: debug: passed
machine.sh: bound: passed
machine.sh: until: passed
machine.sh: end-file: passed
asm.sh: cpu_data_move: normal: passed
asm.sh: cpu_data_move: lockstep: passed
...
asm.sh: cpu_reg_special: lockstep: passed
asm.sh: not applicable: cpu_icache: it runs code in the window before the cache is emptied, which QEMU, with no instruction cache, does not have
...
asm.sh: user: 14 runs, 0 differences
```

`make -C test os` runs the operating systems of [../asc2-tests](../asc2-tests) with [test/os.sh](test/os.sh); `make check` does not run it, since it takes 20 to 30 minutes on the host below, its builds included. It builds their kernels, disks and programs and runs each session of their suites in lockstep mode, with the checks of its suite: the status, the console against the `.expect` file, the screen against the `.frame` file, and the files of the disk that the session leaves. `make -C test os SUITES="xv6 nn"` runs some of the suites:

* `rach2`: the sessions of `kernel-suite`. The showcase prints speeds by the clock of lockstep, which counts instructions, and they must be the emulator's. QEMU keeps no film of the screen for the check of [has_frame.py](../asc2-tests/kernel/has_frame.py), so a second run of `screen` stops where `scenes` prints `frames: 39`, before it gives the screen back to the console, and its `screen-file` must equal [../asc2-demos/scenes.frame](../asc2-demos/scenes.frame).
* `xv6`: the five boots of `xv6-suite`, `usertests` among them.
* `linux`: Linux without the MMU booting the project's `sh`, and its session.
* `linux-mmu`: Linux with the MMU booting to BusyBox's prompt, and its two sessions, the second on the disk that the first leaves, with `/mnt/array` and `/mnt/digits`. The make of [../asc2-tests/linux-mmu](../asc2-tests/linux-mmu) makes the disk in the scratch of [os.sh](test/os.sh).
* `nn`: the programs of `nn-suite`. `digits` and `digits_conv` print the lines of [../asc2-nn/model](../asc2-nn/model), each job prints the lines of its build on the host and retires the instructions of `asc_reftrace` from its `[` to its `]`, and the empty job retires 19 there, as [nn/run.sh](../asc2-tests/nn/run.sh) says. QEMU has no bus, so the bus requests are not counted.

Then [os.sh](test/os.sh) times each boot and session from the same disk, with the same input, to the same stop text: in `asc_reftrace` built with `-O2`, and in QEMU's normal mode with tracing off. Each must reach its text with status 0, and the console of each must end with the text; what it prints on the way is not compared. In `screen` and `showcase` the reference presses the button at the counts of [kernel/screen.events](../asc2-tests/kernel/screen.events) and [kernel/showcase.events](../asc2-tests/kernel/showcase.events). In normal mode those holds would be too short to end a program, as Differences From the Emulator says, so [test/button.py](test/button.py) presses QEMU's button through QMP's `qom-set` instead: each group of presses of the file, between its comment lines, starts when the console prints the line with which its program announces itself, such as `race: `, and its presses come as far apart as the file puts them, at the 8 us that the bridge's clock gains with each instruction in the reference. The table gives the runs in which the machine computes, timed on an AMD Ryzen 9 7950X3D beside other builds:

| Run | Stop text | Instructions | `asc_reftrace`, s | QEMU, s | Times as fast as `asc_reftrace`, higher is better |
| --- | --- | ---: | ---: | ---: | ---: |
| xv6/boot | `$ ` | 3789967 | 0.115 | 0.052 | 2.21 |
| xv6/damaged | `panic: bad log header` | 197789 | 0.012 | 0.023 | 0.522 |
| xv6/shell | `run "make qemu".` | 47636515 | 2.068 | 0.231 | 8.95 |
| xv6/again | `run "make qemu".` | 22135470 | 0.697 | 0.101 | 6.9 |
| xv6/usertests | `run "make qemu".` | 6718858357 | 205.060 | 22.871 | 8.97 |
| linux/boot | `# ` | 23548649 | 0.645 | 0.426 | 1.51 |
| linux-mmu/boot | `# ` | 53397356 | 1.504 | 0.623 | 2.41 |
| linux-mmu/session2 | `reboot: System halted` | 56272053 | 2.792 | 1.061 | 2.63 |
| nn/digits (plain) | the park | 3883144 | 0.172 | 0.018 | 9.56 |
| nn/digits (array) | the park | 1243157 | 0.062 | 0.017 | 3.65 |
| nn/digits_conv (plain) | the park | 27996029 | 1.294 | 0.048 | 27 |
| nn/digits_conv (array) | the park | 15527322 | 0.870 | 0.034 | 25.6 |

Where the machine computes, QEMU is 1.5 to 27 times as fast as `asc_reftrace`: in the boots, the sessions of xv6, `usertests`, the second session of Linux with the MMU and the programs of the network. The damaged boot of xv6 panics after 197789 instructions, too few to pay for the start of QEMU. The sessions of Rach2, from `shell` to `tour`, the session of `linux` and the first of `linux-mmu` wait for the timer or the button, so they are not in the table: in normal mode QEMU keeps the board's time, and they take the board's own time, and in lockstep they run at the emulator's count, a step of the timer each instruction.

## Differences From the Emulator

* The words of the instruction cache are not kept. A program that runs code it has written before it empties the cache, or code whose mapping it has changed with no write to a control register between, may see the new code in QEMU and the old in the emulator. The kernels write a control register when they change a mapping.
* Outside lockstep the tags of the cache are not kept either, and QEMU translates every fetch, also one that the cache would serve with no translation. When a load or a store takes the TLB entry of the page that the code runs from while the cache holds the code, QEMU refills the entry at the next fetch, over another one, and the TLBs differ from then on: a later access may miss in one and hit in the other, and a refused one may report a level of the page table in `cr5` that the emulator does not, as [test/mmu/cache_evict.s](test/mmu/cache_evict.s) shows in normal mode. Lockstep mode keeps the tags and translates as the emulator does.
* The bus between the chip and the bridge is not modeled: its requests, the lost answers and their counts.
* Outside lockstep the devices keep time, not the instructions, so an interrupt there comes at another instruction than in the emulator, and a program that counts the timer's steps in instructions sees the board's rate. The presses of `events` still come at counts of retired instructions, so a hold that lasts seconds in the emulator lasts milliseconds there.
* The user mode answers with ENOSYS the seven calls that Linux 6.18 has and QEMU 11.1 does not know, 463 to 469: `setxattrat`, `getxattrat`, `listxattrat`, `removexattrat`, `open_tree_attr`, `file_getattr` and `file_setattr`. It writes no core dump.
