ASC2 Tests
==========

The tests check every layer of ASC2 against the one below it: the machine, the C compilers, the kernel Rach2, xv6, Linux, the int8 networks on the AI accelerator, the chip and the board. The emulator of [../asc2-emulated/](../asc2-emulated/) is the reference. An assembly program checks itself, a C program must print what the same file prints when it is built for the computer that runs the tests, and a session typed at a shell must show what its `.expect` file holds. The same programs then run on the chip in Verilator, where every instruction and every request on the bus must equal the emulator's, and on the board, where the chip in an FPGA must print what the emulator prints. The overview of the whole platform is in [../Readme.md](../Readme.md), and [Coverage.md](Coverage.md) lists what each program checks.

## Running the Tests

```bash
make
```

This runs the four suites on the emulator: the assembly programs, the long programs, the C programs and the sessions of the kernel. Each suite prints one line for every program that has passed, such as `passed: cpu_add_sub` or `passed: kernel/shell`, and stops at the first one that has failed with a line that begins with `FAILED:` and says what differs. It needs Make, a C compiler, Python 3, and bzip2 and `patch` for TinyCC.

```bash
cd chip/
make
```

This runs the whole chip in Verilator against the emulator, as [Chip](#chip) tells. It needs Verilator 5.032 or later and a clone of the chip's repository beside this one ([../chip.mk](../chip.mk)).

The other suites are targets of their own, because they need clang, GCC or a board, or run for minutes:

| Command | What it checks |
| --- | --- |
| `make clang-suite` | The C programs and the sessions of the kernel, built by clang ([Clang](#clang)) |
| `make gcc-suite` | The C programs and the sessions of the kernel, built by GCC ([GCC](#gcc)) |
| `make linux-suite` | Linux without the MMU boots to its shell and runs a session ([Linux](#linux)) |
| `make linux-mmu-suite` | Linux with the MMU boots to BusyBox, runs programs of musl, and reads a file back after a reboot ([Linux](#linux)) |
| `make xv6-suite` | xv6 boots five times and passes the 35 tests of `usertests` ([xv6](#xv6)) |
| `make nn-suite` | The int8 layers and the two digit recognizers, in plain C and on the AI accelerator ([Neural Networks](#neural-networks)) |
| `make board-suite` | The programs and the sessions of the kernel on the chip in an FPGA board ([Board](#board)) |
| `make board-tang-8m`, `make board-tang-8m-linux` | The kernel and Linux on the 8 MB build of the Tang Nano 20K with its bridge paired, with the figures of the documents ([Board](#board)) |
| `make` in [bus/](bus/) and [devices/](devices/) | The bus unit, the timer and the keyboard receiver of the chip at their pins ([Bus Unit and Devices](#bus-unit-and-devices)) |

On every push, [../.github/workflows/test.yaml](../.github/workflows/test.yaml) runs `make check` here. A tag or a manual run also runs the whole suite in [chip/](chip/) across five jobs.

## Choosing a Check

* `make` runs the four emulator suites. Use it for changes to assembly, C programs and the kernel. The expected files check the console, disks and frames.
* `make check` checks the terminal emulator's disk persistence and adds the bridge firmware tests on the host, the board runner tests and `make chip-smoke`. The smoke test compares six assembly programs with the RTL and exercises slow answers and retries. It needs Verilator. It runs at a desk without either board.
* `make -C chip` compares all the programs with the RTL, including the kernel, debug port, cache, exceptions and safe start. Run it for changes to the machine contract, the simulator or the trace comparison. `make -C chip kernel-8m machine` checks the large memory and the FPGA RAM server. `make -C chip nn` checks accelerator workloads.
* Run the compiler, xv6, Linux and debugger targets above when changing those components. Use the board targets below for bridge timing, the physical wires, the screen and disk transfers. A release exercises the affected components from the same revision; the counts, disk contents and screen frames determine the result.

## Files

| File | What it holds |
| --- | --- |
| [asm/](asm/) | Assembly programs that check themselves. Each one explains a part of the machine in its comments and then checks it |
| [long/](long/) | Assembly programs for `dot4` and the AI accelerator that run for millions of instructions and print sums, with the sums that they must print |
| [c/](c/) | C programs that print their results. Each one is built for the machine and for the computer that runs the tests, and the two outputs must be equal |
| [kernel/](kernel/) | The sessions of the kernel in [../asc2-rach2/](../asc2-rach2/): the lines that are typed to it, and what the console must show |
| [linux/](linux/) | The session of Linux without the MMU in [../asc2-linux/](../asc2-linux/), in the same form, with its own [Makefile](linux/Makefile) |
| [linux-mmu/](linux-mmu/) | The two sessions of Linux with the MMU and the programs of musl that they run, with its own [Makefile](linux-mmu/Makefile) |
| [xv6/](xv6/) | The sessions of xv6 in [../asc2-xv6/](../asc2-xv6/), in the same form, and the script that reads its disk |
| [nn/](nn/) | The measurement of what the AI accelerator saves in the int8 networks of [../asc2-nn/](../asc2-nn/) |
| [gain/](gain/) | The measurement of what the instruction cache and the AI accelerator save |
| [board/](board/) | What runs only on the board: programs for the disk in the flash of the Pico, for `dot4`, for the physical addresses above 16 MB, for the keyboard, for the push button and for the lock of the debug port, with their outputs, the output of the smoke program, a test of all the RAM of the 8 MB build of the Tang Nano 20K, a program that times the blit and the sector read on that build, and the script that runs a session on the board and keeps its console |
| [bus/](bus/) | The test of the chip's bus unit in SystemVerilog against a model of the bridge, with its own [Makefile](bus/Makefile); it is not a part of `make` here |
| [devices/](devices/) | The test of the chip's timer and keyboard receiver in SystemVerilog, with its own [Makefile](devices/Makefile) |
| [chip/](chip/) | The whole chip in simulation, with a program in the place of the bridge that serves the bus from the memory and the devices of the emulator, with its own [Makefile](chip/Makefile) |
| [Makefile](Makefile) | Builds the programs and runs them on the emulator |
| [Coverage.md](Coverage.md) | The list of what each program checks |

## The Four Suites

* `make emu-suite` builds the assembler and the runner if needed, assembles every program of [asm/](asm/) into `build/emu/`, and runs it.
* `make long-suite` runs the four programs of [long/](long/) and compares what they print with the `.expect` files. [long/array_expect.py](long/array_expect.py) computes the total of `array_random` in Python, by the rules of the instructions of the AI accelerator. [long/dot4_expect.py](long/dot4_expect.py) computes the sums of two of the programs once more in Python, by the rule of the instruction and nothing else, and the suite compares that too.
* `make c-suite` builds TinyCC in [../asc2-tcc/](../asc2-tcc/) if needed, then builds and runs every program of [c/](c/) in `build/c/`.
* `make kernel-suite` builds the kernel and its programs in [../asc2-rach2/](../asc2-rach2/), boots the kernel seven times with a disk and typed lines, and compares what the console shows with the files of [kernel/](kernel/), as [Kernel](#kernel) tells.

## How a Program Reports Its Result

The runner is `../asc2-tools/reftrace/asc_reftrace`, the emulator without a screen. It runs a program until the CPU is parked: a `hlt` has run, and no interrupt can wake the CPU.

Every suite runs it with `-r`, which fills the RAM around the variables of a program with the byte `0xff`. The RAM of the real machine is not zero after a reset, so a program that counts on zeros there must fail here too.

A program keeps the number of its current check in `r7`. When a check fails, the program copies `r7` to `r0` and parks the CPU. When all checks have passed, it parks the CPU with `0x600d` in `r0`.

```asm
    li 0x3 r7
    li 0x5 r0
    add 0x2 r0
    cmp 0x7 r0
    jne fail

    li 0x600d r0
    hlt

fail:
    mov r7 r0
    hlt
```

The pass code is not zero. Empty memory is full of zeros, and a zero is the instruction `hlt`, so a program that jumps into empty memory by mistake parks the CPU too.

The runner ends with one of these statuses:

* 0: the program has passed. With `-u`, the console has printed the text of `-u`.
* 1: the program has failed. The runner prints the number of the check.
* 2: the runner could not run the program.
* 3: the CPU has stopped with a double fault.
* 4: the program has not parked the CPU within 100000 instructions. The C suite and the kernel suite raise the limit with `-n`. With `-u`, the console has not printed the text within the limit, or the program has parked the CPU with the pass code before the text.

The programs in `EMU_DOUBLE_FAULT_TESTS` of [asm/tests.mk](asm/tests.mk) pass with the status 3 instead of 0. They check the double fault itself, so a CPU that stops is their right end.

## Files Next to a Program

A program may come with files of the same name:

* `.events`: the bytes that the keyboard sends and the presses of the button, each with the number of instructions that the program has finished before it arrives.
* `.in`: the bytes that the console receives.
* `.expect`: what the program must print on the console.
* `.disk`: the first bytes of the disk. The [Makefile](Makefile) adds four sectors of zeros after them.
* `.bus`: every request that the CPU must send on the bus, one per line, as the runner writes them with `-b`. [../asc2-tools/reftrace/trace_common.h](../asc2-tools/reftrace/trace_common.h) describes the columns.
* `.frame`: what the screen must show at the end.
* `.stop`: the line that the runner must print when the CPU stops with a double fault. The line has the trap record in it.

After a change that changes the requests or the stop on purpose, read the new file in `build/emu/` line by line before it replaces the one in [asm/](asm/). A file taken over unread would hide the very change that the test is there to catch.

## C Programs

A C program of [c/](c/) is linked from these parts:

* [start.s](c/start.s): the first instructions. They set the stack pointer, set the variables without a starting value to zero, call `main`, and park the CPU with the pass code if `main` has returned 0.
* The program itself, `name.c`.
* [out.c](c/out.c): functions that print text and numbers, built on `put_char`.
* [console.s](c/console.s): `put_char`, which writes a byte to the console of the bridge.
* The runtime library of the compiler.

The same `name.c` and [out.c](c/out.c) are built with the C compiler of the computer that runs the tests, with [host.c](c/host.c) as `put_char`. The output of that program is what the machine must print.

A program may have a part in assembly, `name_asm.s`. Then `name_host.c` holds the same functions in C for the build on this computer.

When a program fails, `build/c/name.expect` has the output of this computer and `build/c/name.out` the output of the machine:

```bash
diff build/c/name.expect build/c/name.out
```

The two builds agree only where C leaves no choice, so a program follows these rules:

* It uses `char`, `short`, `int`, and `long long`, with `signed` or `unsigned` where the sign of a `char` matters. `long` and pointers have other sizes on this computer: their sizes are not printed, and they are not fields of a structure whose size or layout is printed.
* It does nothing that C leaves undefined: no overflow of a signed number, no shift by 32 or more or by a negative count, no division by zero, no two changes of one variable in one expression.
* Where the behavior of the machine is its own (a division by zero, memory at a fixed address), the code is under `#ifdef __alm__`, and the other branch prints what the machine must print.

## Kernel

The kernel starts the shell, and the shell reads the console. A session is a file of typed lines, `kernel/name.in`, which the runner gives the console with `-i`. The kernel echoes what it reads, so the console output of a session, `kernel/name.expect`, reads like the screen of a terminal. The disk is `../asc2-rach2/build/tests/disk.img`: the shell, the utilities, and the test programs of [../asc2-rach2/tests/](../asc2-rach2/tests/). The runner saves the disk that a run leaves with `-s`.

The suite has seven sessions:

* `shell`: the shell and the seven utilities, with redirection, wrong names, a line that is typed into a file, and a line that is corrected with Backspace. Its two files hold the bytes of `ctrl+d` and of Backspace and spaces at the ends of lines, all on purpose: an editor that tidies a file must leave them alone. The run must end with the pass code. `../asc2-tools/krffs/asc_krffs` then takes the copy of `ish` that the session has made out of the disk, and the copy must have the bytes of `ish`.
* `again`: a second boot, from the disk that `shell` has left. `cat` must print the files of the first session. `ls` must print what `asc_krffs list` prints for that disk: the lines of a listing start with a space, and the suite compares them with the list and the other lines with [kernel/again.expect](kernel/again.expect). The sizes of the programs change with every change of their code, and so they are in no file here. The last command of the session ends with the exit code 3, and `exit` passes it on: the kernel must print it and stop without the pass code.
* `tests`: the programs `work`, `crash`, `forks`, `execs`, `files`, `dots`, `array`, `load`, and `screen`. Each prints one line for every part of the kernel that it has found right. The disk that they leave must have the files that it had.
* `edit`: the line editor `ed` makes a file, changes it, writes it, and reads it again.
* `screen`: `scenes` and the game `burkut` from the shell, with the presses of the button of [kernel/screen.events](kernel/screen.events). The last picture of the scenes must have the pixels of the bare machine's ([kernel/has_frame.py](kernel/has_frame.py)), and at the end the screen must show the console again ([kernel/screen.frame](kernel/screen.frame)). `make board-suite` runs the same session on the board.
* `showcase`: the programs of the showcase, from the disk of the machine itself (`../asc2-rach2/build/system.img`; the disk of the tests has no room for them). The presses of [kernel/showcase.events](kernel/showcase.events) take each one through its pictures and end it with a hold; the benchmark `mark` ends the session.
* `tour`: the program `tour` with no press at all: it starts the programs of the showcase one after another, and each one shows itself and ends.

What the last two sessions print depends on when a press reaches a program, and so on how long the programs before it took to load. After a change of the disk or of the kernel the lines differ; when the difference is what the programs should say, copy `build/kernel/showcase.out` and [showcase.frame](kernel/showcase.frame) (or `tour.out` and [tour.frame](kernel/tour.frame)) over the files of [kernel/](kernel/). After every session `asc_krffs check` must find the file system of the disk sound.

At the end of a session, before the kernel says goodbye, one line says that the scheduler's network got the same sum from `dot4` and from C at every turn; the kernel stops with a message at the first sum that differs. The next line tells the least number of free pages that the kernel has seen. In `again` it is the cost of a command: the shell, its copy, and the program together leave 26 of the 48 pages of RAM free.

When a session fails, the files of the run are in `build/kernel/`:

```bash
diff kernel/shell.expect build/kernel/shell.out
```

The output must not depend on how many instructions fit between two timer interrupts, because that number differs on the chip and on the board. A test program that needs an order between two processes makes it itself: with `waitpid`, or with a file that one process makes and the other waits for. After a change of the kernel that changes the output on purpose, read the new output in `build/kernel/` line by line before it replaces the file in [kernel/](kernel/).

## Clang

`make clang-suite` runs the C suite and the kernel suite with the programs and the kernel compiled by clang at `-O2` and linked by `ld.lld`, which `make` in [../asc2-llvm/](../asc2-llvm/) builds with the runtime library; the files of the runs are in `build/clang/`. A firmware image takes its layout from [../asc2-llvm/test/link/firmware.ld](../asc2-llvm/test/link/firmware.ld), and a program of Rach2 from [../asc2-llvm/test/link/program.ld](../asc2-llvm/test/link/program.ld), the layout that TinyCC's linker gives it. A program loses its symbols, as one of TinyCC does, because `execs` of [../asc2-rach2/tests/](../asc2-rach2/tests/) reads the program `args` whole into 4096 bytes. The output of each C program must be the same as with TinyCC.

The kernel and the programs that clang builds are smaller and faster than those of TinyCC, and so a session is compared with its file in [kernel/clang/](kernel/clang/) when there is one there, and with the file of [kernel/](kernel/) when there is not. The files there differ from those of TinyCC in the sizes of `ish`, the addresses of the instructions that stop a process, the least number of free pages, and the lines of `screen`, `showcase` and `tour` that depend on when a press reaches a program. In `tests` the program `work` repairs no page fault: the `volatile` array of `use_stack` in [../asc2-rach2/tests/work.c](../asc2-rach2/tests/work.c) is never passed out of the function, and LLVM's optimizer splits it into one variable for each byte that the function touches, which leaves the three pages of the stack below untouched. A file of [kernel/clang/](kernel/clang/) is made as one of [kernel/](kernel/) is: from `build/clang/kernel/`, after its lines have been read one by one.

## GCC

`make gcc-suite` runs the C suite and the kernel suite with the programs and the kernel compiled by alm-elf-gcc at `-O2`, which `make` in [../asc2-gcc/](../asc2-gcc/) builds with libgcc, and linked by `ld.lld` with the archive of libgcc and the linker scripts of `clang-suite`; `make gcc-c-suite` and `make gcc-kernel-suite` run one each, and the files of the runs are in `build/gcc/`. The suite builds with `-fno-isolate-erroneous-paths-dereference`: GCC would turn a write through a pointer that it proves null into a call of `abort`, which the kernel does not have, and `crash` of [../asc2-rach2/tests/](../asc2-rach2/tests/) writes through NULL to fault.

The sessions of the kernel are compared with the files of [kernel/gcc/](kernel/gcc/), which differ from those of clang in the sizes of `ish`, the addresses of the instructions that stop a process, the least number of free pages, and the lines that depend on when a press reaches a program; they are made from `build/gcc/kernel/`.

## The Programs of an SDK

```bash
make SDK=../asc2-sdk/build/asc2-sdk emu-suite c-suite kernel-suite clang-suite gcc-suite
```

`SDK` names the folder of an unpacked SDK. The suites then take the assembler, `asc_reftrace`, `asc_elf2fw`, `asc_krffs`, the three compilers with their runtime libraries and the linker scripts from the package and build none of them, so they check the programs that the package holds. Rach2 is built into `build/sdk/rach2`, apart from the tree's own build. The path may not hold a space.

## Linux

Both suites of Linux build the kernel of [../asc2-linux/](../asc2-linux/) with the clang of [../asc2-llvm/](../asc2-llvm/), put it on a disk, and boot it with the loader on the machine with 8 MB of RAM. The tree of the kernel comes from `make tree` in [../asc2-linux/](../asc2-linux/), which fetches the archive of the release the first time. Each run prints the number of instructions it has run.

`make linux-suite` builds the kernel without the MMU into `linux/build/kernel`, with the programs of its `user/` in the initramfs, and makes two runs:

* `boot` ends at the shell's first prompt.
* `session` types the lines of [linux/session.in](linux/session.in) at the prompts, one at each `# `, until `exit` ends the shell, `/init` asks the kernel to halt and the CPU is parked. The console from the first prompt on must be [linux/session.expect](linux/session.expect); the numbers of `/proc/meminfo` change with every change of the kernel and are replaced by `N` on both sides. A run that does not park the CPU within 200000000 instructions fails.

`make linux-mmu-suite` builds the kernel with the MMU, `alm_defconfig`, with the BusyBox root of [../asc2-linux/rootfs/](../asc2-linux/rootfs/) in its initramfs and in ext2 on the disk's first partition. It builds the musl of [../asc2-musl/](../asc2-musl/) itself, and makes three runs:

* `boot` ends at the shell's first prompt. No line before the prompt may say `failed`, as a refused mount of the start does.
* `session1` types [linux-mmu/session1.in](linux-mmu/session1.in). It lists the root, runs `ps` and `free`, a pipe of three programs and a loop that starts `/bin/true` 200 times, runs three programs of musl from the ext2 image, writes a file to `/mnt` and reboots.
* `session2` boots the disk that the first run left, reads the file back with [linux-mmu/session2.in](linux-mmu/session2.in) and halts.

The three programs of `session1` are these:

* `/mnt/process`, from [linux-mmu/process.c](linux-mmu/process.c), checks that a child of `fork` writes its own copy of a page and leaves its parent's word as it was; that `brk` grows the heap by 1 MB, every page of which is written and read back, and shrinks it again; that the stack grows by 64 frames of 4 KB, each at least 4 KB below the last and each read back after the deeper calls have returned; and that a load from a bad address gives `SIGSEGV` with that address to a handler, and ends a child that has none.
* `/mnt/array`, from [linux-mmu/array.c](linux-mmu/array.c), checks that the registers of the AI accelerator are each process's own across a switch, a signal handler, `fork` and `exec`.
* `/mnt/digits` is the recognizer of [../asc2-nn/](../asc2-nn/) in its array form; the session keeps the line of its count.

Each console from the first prompt on must be its `.expect` file, with numbers and the names of months replaced, except on the lines that begin with `= `; the kernel must report no fault of its own. Each make keeps its disks in a new directory of `build/tmp` and removes it however its runs end.

`make board-disk` in [linux-mmu/](linux-mmu/) writes `linux-mmu/build/board-disk.img`, a disk of the same kernel and the three programs of `session1` for the flash of the bridge, with an ext2 of 224 KB right after the kernel that holds only the programs, without their symbols. It prints its number of sectors, the `DISK_SECS` of the bridge's firmware ([../asc2-bridge/](../asc2-bridge/)), how many sectors that is under 920, and the blocks that the ext2 has free for the file that `session1` writes; a disk of more than 920 sectors fails, and so does an ext2 with fewer than 4 blocks free, or one whose free blocks `dumpe2fs` cannot tell as a number; a folder where the disk goes is refused, since the disk would be moved into it. `make board-session1` there runs `session1` from that disk on the machine of the Tang Nano 20K, `asc_reftrace_tang`.

## xv6

`make xv6-suite` builds xv6 and its disk in [../asc2-xv6/](../asc2-xv6/), boots it five times on the machine with 8 MB of RAM, and compares what the console shows with the files of [xv6/](xv6/). It is not one of the four suites, because it runs for minutes. Its first line gives the number of instructions from the reset to the first prompt of the shell.

xv6 starts its shell as the kernel above does, and a session is again a file of typed lines, `xv6/name.in`, with the console output that it must give, `xv6/name.expect`. Three things differ:

* The machine has 8 MB of RAM, so the runner is `asc_reftrace_8m`.
* xv6 has no call that stops the machine, so the runner ends four of the five sessions at a text of the console (`-u`): `boot` at the first prompt of the shell, `$ `, and `shell`, `again` and `usertests` at the last words of the `README` of xv6, `run "make qemu".`, which the `cat` of their last line prints. A session that never prints its text fails at its limit of instructions. `grep` cannot end a session: the `README` has no new line at its end, and `grep` of xv6 prints only lines that have one. `damaged` has no `-u`: it runs to the halt of a panic, and the runner must end with the status 1 and report the failure code `0xdead`, which `panic` leaves in `r0`.
* No tool on this computer checks the file system of a disk after a session. [xv6/disk.py](xv6/disk.py) only reads one: it lists a directory as `ls` of xv6 does, writes out a file, and tells which sectors hold the blocks of a file.

The suite has five sessions:

* `boot`: the first boot, from the disk that `mkfs` has made, `../asc2-xv6/build/fs.img`, with nothing typed. `init` makes the file of the console and starts the shell, and the run ends at the first prompt, `$`. The suite prints the number of instructions up to there, about 3.6 million.
* `damaged`: a boot from a copy of the disk of `mkfs` whose log header names 30 blocks, one more than the log holds. The kernel must print `panic: bad log header` and halt with `0xdead`, and the copy must be as it was. The return addresses that the panic prints move with every change of the code, and the suite writes `?` over them before it compares.
* `shell`: a boot from the disk that `boot` has left, and eight commands: `ls`, a pipe from `echo` into `wc`, `grep` with a pattern, `mkdir`, `cat` of `README` into a file of the new directory, `ls` of that directory, `forktest`, which fills the table of processes, and `cat README`. The copy must then have the bytes of `README` on the disk that the run has left, with two of its blocks in one sector. A sector of the disk is 4 KB, eight blocks of xv6, and the disk writes whole sectors: the driver reads the sector, changes one block, and writes the sector back. A driver that did less would lose the first block of a sector at the write of the second.
* `again`: a boot from the disk that `shell` has left, with `ls`, `ls dir`, and `cat dir/copy`. The kernel has nothing in its memory after a reset, so what it shows here comes from the disk.
* `usertests`: the tests of xv6 for its system calls, 35 of them, which [../asc2-xv6/user/Readme.md](../asc2-xv6/user/Readme.md) describes. The program must print `ALL TESTS PASSED`, and `cat README` ends the session. It runs about 6.6 billion instructions, which take three minutes, most of the time of the suite.

The lines that `ls` prints are in no `.expect` file, because the sizes of the programs change with every change of their code. The suite takes them out of the console output and compares them with what [xv6/disk.py](xv6/disk.py) lists on the disk; the other lines must be those of the `.expect` file. In `usertests` the kernel prints a line for each process that it kills for a fault, with the address of the instruction, and the suite writes `0x?` over that address before it compares.

The sessions run in a directory of their own, `build/tmp/xv6-suite.XXXXXX`, which the suite removes when it ends, whether a session fails, a signal stops it, or all pass. A session that fails prints the first lines of the difference between what it expected and what it got: in `shell`, `again` and `usertests` the other lines against the `.expect` file, or the lines of `ls` against those of the disk.

## Neural Networks

`make nn-suite` runs the tests of the layers of [../asc2-nn/](../asc2-nn/) and its two digit recognizers, dense and convolutional, which must each name the digit of 20 test pictures in both forms, in plain C and on the AI accelerator. It then builds the jobs of [nn/measure.c](nn/measure.c) in both forms and on this computer, with the instruction cache on ([nn/start.s](nn/start.s)), and checks every output against this computer's. It prints the retired instructions and bus requests of one unit of work, plain against array: the call of the job alone, from the first fetch of `NAME_job` to its `ret`, with the instruction cache empty, as `-j` of `asc_reftrace` counts it ([nn/build.sh](nn/build.sh), [nn/run.sh](nn/run.sh)).

`make nn` in [chip/](chip/) runs the two recognizers on the chip in step with the emulator, then every job on the chip's own time for a bridge that answers at once and after 4 clocks, and prints the clocks of the same call, from its first fetch to the clock its `ret` retires, which `-j` of `asc_trace` counts. The instructions that retire in the call must be those of `asc_reftrace`. The marks `[` and `]` on the console only frame the run: the log must have one whole record of each, `[` first, both within the clocks of the trace, and the call must fit between them. The figures are in [../asc2-nn/Readme.md](../asc2-nn/Readme.md).

## Board

`make board-suite` runs the programs on the board: the chip in the FPGA of a DE10-Lite or a Tang Nano 20K, and a Pico or an RP2350 board with the firmware of [../asc2-bridge/](../asc2-bridge/), both on the table and loaded. It runs the smoke program of [../asc2-firmware/](../asc2-firmware/), a program for the disk of the Pico ([board/disk.s](board/disk.s)), a program for the instruction `dot4` ([board/dot4.s](board/dot4.s)), a program for the physical addresses above 16 MB ([board/high.s](board/high.s)), the four programs of [long/](long/), the C programs, and the three sessions `shell`, `again` and `tests` of the kernel. Each program must print what it prints on the emulator; [board/hello.expect](board/hello.expect), [board/disk.expect](board/disk.expect), and [board/dot4.expect](board/dot4.expect) are the outputs of the first three. A line of `passed` gives the number of bus transactions and of those that broke off and were repeated.

For the kernel the target writes the disk image into the flash of the Pico with `picotool`, reads the disk back after the sessions, and checks it as the kernel suite checks the disk of the emulator. The session `screen` runs on the board too, with the presses of the button. One C program also starts with its CPU held, runs its first 40 instructions one at a step, each compared with the emulator's trace, and is stopped and let go once more in the middle of its run. The target takes about ten minutes, most of them for the session `tests`.

One invocation of `make` holds the bench across all its board goals, including nested kernel sessions. The runner reserves loopback TCP port 41782 for the lifetime of the run. It accepts no connections. A second invocation, even from another checkout, stops before contacting the board. Each bridge command checks the board number on the connection it uses.

Before a target writes the bridge disk, the runner saves it in a new directory under `kept-disks/`, beside the board number in `board.id`. It prints the command to restore that disk to the same board. A failed backup stops the run before the first write. `make clean` leaves these backups in place.

The kernel prints the RAM it has, so on the 8 MB build of the Tang Nano 20K its sessions are run with `make board-suite BOARD_RAM=8M`. `board-suite` takes the lock of the board before anything else, so a second run stops before it writes the lines that the first one checks. It then runs `make board-tang`: the sessions of the kernel, with the same kernel and disk, on `asc_reftrace_tang` of [../asc2-tools/reftrace/](../asc2-tools/reftrace/), the machine of that build, into `build/board/tang/`. What the console shows there is what the board must show. Every other check of the target is the same.

With the bridge paired, the disk and the blits of the 8 MB build reach all of RAM, as on `asc_reftrace_8m`. Two targets run that build, each first on `asc_reftrace_8m`, into `build/board/8m/`, then on the board; neither is a part of `board-suite`:

* `make board-tang-8m` runs the kernel's sessions of `board-suite` against the console of `asc_reftrace_8m`. It then runs the sessions `showcase` and `tour`, with the presses of the button for the showcase, and [board/time8m.s](board/time8m.s), which times the blit of a picture of 128 by 64 and the read of a sector, each with the data in the RAM of the bridge, in the SDRAM and across both. The results and the speeds that the programs print depend on the clock, so the board must show the other lines of the emulator, and the lines of `time8m` with other numbers. It prints the times of `time8m`, the longest blit from the SDRAM in the chip's clocks, and the RAM that the kernel reports. The bridge has the firmware with its disk of 64 sectors.
* `make board-tang-8m-linux` runs the two sessions of [linux-mmu/](linux-mmu/) from the disk of its `board-disk`, and the session of [linux/](linux/) from a disk of the same size, each of which must show the lines of its suite. The target prints the new directory under `build/board/8m/` that holds the session logs. The bridge has the firmware with the size of the disks, which the target prints. For each kernel it prints the seconds in which the loader reads it from the disk, the seconds to the shell's first prompt, and the RAM that Linux reports. The first session with the MMU takes the longest: it runs about 334 million instructions.

[board/session.py](board/session.py) runs these sessions on the board: it types each line at its prompt, presses the button after the lines that ask for it, keeps what the console shows, and prints the seconds to the texts that the target marks, with the counts of the bridge.

`make board-suite` first runs the checks of the devices, each of which is also a target of its own:

* `make board-keys` checks the keyboard. The bridge sends three bytes as a keyboard does, and [board/keys.s](board/keys.s) must print them; [board/keys.events](board/keys.events) gives the emulator the same bytes, and [board/keys.expect](board/keys.expect) is the output. It needs the two wires of the keyboard, from GP16 and GP17 of the Pico to the two keyboard pins of the board.
* `make board-lock` checks the lock of the debug port. [board/lock.s](board/lock.s) prints a line, locks the port, and prints what `cr8` reads. The bridge reads the port while the CPU is held before its first instruction, where it must be open, and after the last line, where it must show the lock and no register.
* `make board-regs` then reads the registers of another program through the port after a reset. It and `make board-lock` need the three wires of the debug port.
* `make board-button` checks the push button, a device of the bridge. [board/button.s](board/button.s) sleeps, the bridge plays two presses, and the program must count two interrupts and two presses; the emulator runs it first with the presses of [board/button.events](board/button.events).
* `make board-screen` checks the screen, a device of the bridge. It runs the scenes of [../asc2-demos/](../asc2-demos/) and compares the frame that the bridge has sent to the display with the frame of the emulator, pixel for pixel.

Neither the button nor the screen needs a hand on the button or an eye on the display. [asm/rp_screen.s](asm/rp_screen.s) and [asm/rp_button.s](asm/rp_button.s) check the registers of both on the emulator and on the simulated chip.

## Measurements

Three targets measure and are not tests, though each checks the values that it computes.

`make measure` runs the program `load` under the kernel with three ways to choose the length of a turn and prints what the scheduler has counted ([../asc2-kb/sched-network.md](../asc2-kb/sched-network.md)).

`make gain` writes six small jobs in assembly (a neuron of a layer, a small network, a filter, a vertex times a matrix, a neuron of one-bit inputs, a step of learning), each with the instructions that the chip had before the AI accelerator and with those of the accelerator. It runs them without and with the instruction cache, and prints the requests on the bus that one unit of work takes ([gain/gain.py](gain/gain.py), [../asc2-kb/array-design.md](../asc2-kb/array-design.md)). Every value that a job stores is compared with a model in Python.

`make board-gain` measures the time of the same jobs on the board, and `make gain` in [chip/](chip/) their clocks on the simulated chip ([gain/gain_time.py](gain/gain_time.py)). On the board a program reads the clock of the bridge, in microseconds, at its start and at its end; a run that fails gives no time, whatever it has printed. On the simulated chip the test counts the clocks while the chip runs on its own time, for a bridge that answers at once and for one that answers after 4 clocks, as the bridge of the bench does at 12.5 MHz. Every program first runs on the emulator, where its values are compared with the model.

## Bus Unit and Devices

```bash
cd bus/
make
```

This needs Verilator 5 and Yosys. [asc_bus_tb.sv](bus/asc_bus_tb.sv) runs the bus unit of the chip and its two input filters ([ttsky26e-almurut2/src/asc_bus.sv](https://github.com/toksaitov/ttsky26e-almurut2/blob/main/src/asc_bus.sv), [ttsky26e-almurut2/src/asc_reset_filter.sv](https://github.com/toksaitov/ttsky26e-almurut2/blob/main/src/asc_reset_filter.sv), and [ttsky26e-almurut2/src/asc_irq_filter.sv](https://github.com/toksaitov/ttsky26e-almurut2/blob/main/src/asc_irq_filter.sv), from the clone of the chip's repository beside this one) at their pins against a model of the bridge that follows [../asc2-kb/bus-protocol-v1.md](../asc2-kb/bus-protocol-v1.md). Its header comment lists what it checks; the last line of a run is `PASS`. `make` runs the first five of these targets:

* `make lint`: Verilator's lint on the three files.
* `make sim`: the test with a short time-out of the bus unit, so that a fault is over quickly.
* `make tear`: the test with the input that throws the bus unit back to idle in the middle of a transaction.
* `make mutants`: fourteen broken copies of the files; the test must fail on each, and the last line is `mutants: all fourteen noticed`.
* `make gates`: the test on the gates that Yosys makes from the files.
* `make long`: `sim` and `gates` with the time-out of the chip, 65536 clocks. It takes minutes.
* `make formal`: bounded proofs of the bus unit with SymbiYosys ([bus/formal/](bus/formal/)): every request ends, no state is without a way out, the chip never drives the bus while the bridge may, and the bus is given up by the stated rule only. The proofs take a long time.

`make` in [devices/](devices/) runs the timer and the keyboard receiver of the chip at their ports, through corners that the programs of the suites do not reach, since each falls on the very clock in which something happens ([asc_devices_tb.sv](devices/asc_devices_tb.sv)). It runs `lint`, `sim`, and `mutants`, two broken copies of the files on which the test must fail. The last line of a run is `PASS`.

The top module of the chip has a test of its pins in [../asc2-targets/tiny-tapeout/](../asc2-targets/tiny-tapeout/), and the same test for cocotb is in [ttsky26e-almurut2/test/](https://github.com/toksaitov/ttsky26e-almurut2/tree/main/test). Both serve the chip the same program of six instructions and check its pins. The cocotb test also runs programs of [asm/](asm/) on the chip, from images that it keeps: [Chip](#chip) below tells how they get there.

## Chip

```bash
cd chip/
make
```

This needs Verilator 5.032 or later: Verilator 5.020, which Ubuntu 24.04 has, stops at the warning `UNOPTFLAT` on the sources of the chip. [asc_trace.cpp](chip/asc_trace.cpp) runs a firmware image on the hardware description of the chip, as `asc_reftrace` runs it on the emulator, and prints what `asc_reftrace` prints. The chip is the Tiny Tapeout top module, with the files of its repository read from the clone beside this one ([../chip.mk](../chip.mk)). The program stands in for the bridge at its pins: it drives the clock and the reset, answers the requests on the bus as [../asc2-kb/bus-protocol-v1.md](../asc2-kb/bus-protocol-v1.md) asks of the bridge, sends the bytes of the keyboard as frames on its two pins, and holds the interrupt line. The memory and the devices that it answers from are the emulator's own code, so a firmware image meets the same machine in both tools.

The emulator moves its devices once per instruction, and the chip has a clock. The program keeps the two in step: it holds the CPU between two instructions with the `STOP` pin, lets one instruction run, and then gives the devices their time, which is one step of the timer, the byte of the keyboard if one is due, and the level of the interrupt line. [../asc2-kb/cpu-design.md](../asc2-kb/cpu-design.md) says more under The Hooks for Tests and for the Bench.

`make` runs these targets in turn, and each prints a `passed:` line for what it has checked:

* `make cocotb-check` checks the programs that the chip's repository keeps for its cocotb test, in [ttsky26e-almurut2/test/programs/](https://github.com/toksaitov/ttsky26e-almurut2/tree/main/test/programs). That repository has no assembler, so it holds the images of the programs in `COCOTB_TESTS` of the [Makefile](chip/Makefile), with their `.bus`, `.stop`, and `.events` files. The target builds them again and fails if a file there differs, is missing, or is left over. `make cocotb-copy` writes them anew, after a change of such a program or of the assembler; run the cocotb test of the chip after it.
* `make suite` runs every program of [asm/](asm/) on the emulator and on the chip. The two runs must end the same way and write the same lines of CPU state, the same requests on the bus, the same console output, and the same last words.
* `make slow` repeats three programs with a bridge that takes 500 clocks to answer.
* `make faults` repeats two programs with every fifth answer held back once.
* `make debug` repeats every program of [asm/](asm/) but `cpu_icache`, whose instruction cache a read of the port would empty, and the kernel's session `tests` with the debug port read at its three pins, after every seventh instruction of a program and after every 499th of the kernel. All 644 bits of the port are read with the CPU held, and `ip`, the twelve registers, `cr1` to `cr4`, the bits A and C of `cr0`, and the bit of the safe start must be the values inside the chip. The run must also stay the run of the emulator, so a read changes nothing. This target takes about fifteen minutes on an AMD Ryzen 9 7950X3D.
* `make safe` runs every program of [asm/](asm/) with `SAFE_N` low at the reset, the safe start, where every fetch carries its address and the cache keeps nothing, against the emulator's safe start. The requests on the bus are compared too, and the debug port must show the bit of the safe start. `cpu_fetch_next`, `mmu_fetch_next` and `cpu_icache`, which check the very bytes that the safe start changes, are left out.
* `make safe-fault` repeats the safe start on two broken copies of the instruction cache, one that reports a hit for every address and one with every valid bit stuck high. With `SAFE_N` low the chip must still run every program as the emulator does.
* `make lock` watches the pin of the debug port in every clock while `cpu_dbg_lock` locks the port: the pin must be low from the first clock of the lock on.
* `make lock-irq` runs `cpu_dbg_lock_irq`, which locks the port with interrupts on, once with no interrupt request and then with the request raised from each clock of the 120 before the lock and the 16 after it. In every run the program must end well and the pin must go low in the clock of the lock, and the runs must include a request served before the lock, one standing in its clock, and one after it.
* `make programs` runs the long programs, the C programs and the kernel in the same way. The kernel runs its sessions `shell` and `tests`, and the two runs must also leave the same disk. The programs run for millions of instructions, so only a checksum of their lines of CPU state is kept. This target takes about twenty-one minutes on the same computer.
* `make own-time` runs all of these programs once more on a chip that is left alone, as on a board. This target takes about fourteen minutes on the same computer.

These targets are not a part of `make`:

* `make kernel-8m` runs the kernel's sessions and `ram.s` of [../asc2-tools/reftrace/](../asc2-tools/reftrace/) in the same way on the chip behind a bridge with 8 MB of RAM, `build/obj-8m/asc_trace_8m`, compared with `asc_reftrace_8m`. `ram.s` must find the 8 MB. `make chip-8m` one level up runs it.
* `make machine` runs the same programs on the whole machine of the Tang Nano 20K with 8 MB, [chip/machine/asc_machine_top.sv](chip/machine/asc_machine_top.sv): the chip, and from [../asc2-targets/tang-nano-20k/](../asc2-targets/tang-nano-20k/) the FPGA's way into RAM (`asc_ram_bridge.sv` and the modules in it), the controller of the SDRAM and the model of the SDRAM, wired as in the board's top. `asc_trace.cpp`, built with `RP_BEHIND_FPGA`, plays a bridge of v1 at the board's wires, so the FPGA stays unpaired and the copier's orders and the pictures do not run; the comment of the module names what else stands in for the board. The chip's requests on the bus, which the server logs, must be the emulator's, and the bridge's must be the emulator's that the server sends on ([chip/machine/bridge_rows.awk](chip/machine/bridge_rows.awk)). Then a word of the SDRAM is turned over under `ram.s`, and the run must part from the emulator's.
* `make linux-8m` boots Linux of [linux/](linux/) on the same chip to the shell's first prompt, and runs its session, in the same way. It prints the transactions of the boot on the bus and the seconds they take at 110000 a second, the rate of the real chip with an RP2040. This target takes about eleven minutes. `make chip-linux-8m` one level up runs it; it needs the clang of [../asc2-llvm/](../asc2-llvm/).
* `make xv6-8m` boots xv6 of [../asc2-xv6/](../asc2-xv6/) on the same chip to the shell's first prompt, in the same way, and prints the instructions and the transactions of the boot and their seconds at 110000 a second. It then types [chip/xv6/session.in](chip/xv6/session.in), with `ls`, a pipe and `cat README`, to the last words of the `README`. The console must be [chip/xv6/session.expect](chip/xv6/session.expect) apart from the lines of `ls`, which must list the saved disk as [xv6/disk.py](xv6/disk.py) reads it. This target takes about nine minutes.
* `make linux-mmu-8m` boots Linux with the MMU of [linux-mmu/](linux-mmu/) on the same chip to the shell's first prompt in the same way, then types the lines of [chip/linux-mmu/chip-session.in](chip/linux-mmu/chip-session.in) at its prompts, which run `/mnt/process` and halt the machine. The console must be the lines of [chip/linux-mmu/chip-session.expect](chip/linux-mmu/chip-session.expect). It prints the instructions of each run, their transactions on the bus and the seconds of the boot's at 110000 a second. This target takes about 35 minutes. `make chip-linux-mmu-8m` one level up runs it; it needs the clang of [../asc2-llvm/](../asc2-llvm/).
* `make linux-mmu-8m-long` runs the two sessions of `make linux-mmu-suite`, [linux-mmu/session1.in](linux-mmu/session1.in) and [linux-mmu/session2.in](linux-mmu/session2.in), on the same chip in the same way, in this order: each side boots in the second session the disk that it saved at the reboot of the first, and the two saved disks must be the same. Each console must be its `.expect` file. It prints the instructions of each session, their transactions on the bus and the seconds that the runs in step took. The first session takes about 298 million instructions and 22 billion clocks, so the target gives them limits of their own, 600 million and 40 billion. It keeps its outputs, saved disks and bus logs of several gigabytes in a new directory of `build/tmp`, which goes however the runs end. This target takes about two hours, and no other target runs it.
* `make nn` runs the networks of [../asc2-nn/](../asc2-nn/), as [Neural Networks](#neural-networks) tells. This target takes about seven minutes.
* `make gain` prints the clocks of the jobs of [gain/gain.py](gain/gain.py), as [Measurements](#measurements) tells.

`TRACE_MAX_CLOCKS` on the command line of make sets the limit of clocks of every run of the chip in these targets, four billion if not given, and `PROGRAM_MAX_RETIRED` the instructions on both sides of the long runs, from the kernel's session of `make debug` on, 100 million if not given. `make linux-mmu-8m` gives its session ten billion clocks of its own. `make gain` keeps the limit of `asc_trace` itself, also four billion clocks.

`GROUPS` names the groups of programs that a target runs: `asm`, `long`, `c`, and `kernel`, all four if it is not given. `make GROUPS=kernel programs` runs the kernel's sessions in step and nothing else, and `make GROUPS=asm` runs every target with the programs of [asm/](asm/) alone. The jobs of the GitHub workflow, [../.github/workflows/test.yaml](../.github/workflows/test.yaml), share the suite in this way, since the whole of it takes more than an hour on one of GitHub's runners.

In `make own-time` the program does not keep the two in step. The `STOP` pin stays low, the timer steps once in 256 clocks, and the devices of the bridge move once per finished instruction. An interrupt then arrives at another instruction than in the emulator, so the lines of CPU state and the requests on the bus differ, and the target compares what must not: the way the run ends, the console output, and the last words.

```bash
build/obj/asc_trace [-n max_retired] [-c max_clocks] [-I irq_from] [-q] [-r] [-t] [-S] [-k] [-j start,return] [-w answer_delay] [-f fault_period] [-g debug_period] [-e event_file] [-i console_input_file] [-o console_output_file] [-d disk_file] [-s disk_output_file] [-b bus_log_file] [-u until_text] [-p prompt_text] path_to_binary
```

* `-w` makes the bridge slow: it lets that many clocks pass before it answers a change of `REQ`.
* `-f` holds back the answer to the first attempt at every transaction with that number. The chip waits, stays quiet, and sends the transaction again. The bridge answers a second time and does not repeat the access.
* `-g` reads the debug port at its pins after every instruction with that period and compares it with the registers of the chip.
* `-c` is the number of clocks after which the program gives up, four billion if not given.
* `-t` leaves the chip on its own time, as `make own-time` does, and prints no lines of CPU state.
* `-S` holds `SAFE_N` low at the reset, so the chip takes the safe start; `asc_reftrace -S` is the emulator's side.
* `-k` makes the debug port show a bit of `ip` that is 1 before every instruction and watches the pin of the port in every clock: from the first clock of a lock on, the pin must be low.
* `-I` holds the interrupt line high from that clock on.
* `-j` counts one call as the option of `asc_reftrace` does, but in clocks: it prints `window` on the standard error at the end, the instructions that have retired in the call and the clocks from the first clock of the fetch of `start` to the clock in which the call's `ret` retires.
* The other options are the ones of `asc_reftrace`.

The program stops with an error when the chip breaks a rule of the bus: both sides drive the bus, the chip does not leave the bus a clock before it hands it over, the header of a request is not valid, or the chip repeats a transaction that was answered. When a program fails, the files of the two runs are in `build/emu/` and `build/chip/`:

```bash
diff build/emu/name.trace build/chip/name.trace | head
```

The comment of `trace_print_row` in [../asc2-tools/reftrace/trace_common.h](../asc2-tools/reftrace/trace_common.h) names the columns of a line. The first line that differs shows where the two runs part.

## Adding a Program

For an assembly program:

* Start the file with a comment that explains the part of the machine under test, as the existing programs do.
* Number the checks in `r7` and end as shown above. A program that turns interrupts on turns them off with `cli` before its last `hlt`.
* Do not count on exact times. The timer and the devices of the bridge run at other speeds on the chip, so wait in a loop with a limit for what must happen.
* Add the name to `EMU_TESTS` in [asm/tests.mk](asm/tests.mk) and a line to [Coverage.md](Coverage.md). The program then runs on the emulator and, with `make` in [chip/](chip/), on the chip.
* Break the emulator in the place that the new check guards, see the program fail, and restore the emulator.

For a C program:

* Start the file with a comment that explains how C uses the machine for the feature under test.
* Print every result with the functions of [out.h](c/out.h), and return 0 from `main`.
* Add the name to `C_TESTS` in [programs.mk](programs.mk) and a line to [Coverage.md](Coverage.md).
* Break the code generator or the runtime library in the place that the new check guards, see the program fail, and restore it.

For a check of the kernel:

* Add it to the program of [../asc2-rach2/tests/](../asc2-rach2/tests/) that it belongs to, with one line of output when it is right: `check` of [tests/check.h](../asc2-rach2/tests/check.h) prints the line, or the same line after `FAILED`. A new program gets a name in `TESTS` of [../asc2-rach2/Makefile](../asc2-rach2/Makefile) and a line in [kernel/tests.in](kernel/tests.in).
* A check of the shell or of a utility is a line of [kernel/shell.in](kernel/shell.in).
* Add the new lines to the `.expect` file and a line to [Coverage.md](Coverage.md).
* Break the kernel in the place that the new check guards, see the suite fail, and restore the kernel.

For a check of xv6:

* Add a line to [xv6/shell.in](xv6/shell.in) before its last one, which ends the session, and what the console must show for it to [xv6/shell.expect](xv6/shell.expect). The `ls` of the session stays its first line: it is compared with the disk that `boot` has left, so it comes before every command that changes the root directory.
* Break xv6 in the place that the new check guards, see `make xv6-suite` fail, and restore xv6.
