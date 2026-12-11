Alm in GDB
==========

This directory contains the Alm port of GDB, the debugger of GNU: the files that add Alm to GDB and to the libraries BFD and opcodes that it reads programs with. Alm is the instruction set of the Almurut II SoC, the chip of ASC2, the AUCA Simple Computer 2. With this port GDB 18.1 debugs the programs of clang and GCC, in C and in assembly, on the debug server of the emulator and in QEMU; in Rach2 through its own debug server, in the emulator, in QEMU and on the Tang Nano 20K board; and in Linux through kgdb, in the emulator and on the same board. It stops at breakpoints, steps through C and assembly, shows the registers of the CPU, of the system and of the AI accelerator, calls the functions of a program, and follows a backtrace from a handler of Rach2 or Linux into the code that the trap interrupted. The overview of the whole platform is in [../Readme.md](../Readme.md).

GDB is 25 MB of compressed sources, so the directory holds only what is ours, and the build takes the rest from the release of GDB. The directories [bfd/](bfd/), [opcodes/](opcodes/), [include/](include/) and [gdb/](gdb/) repeat the layout of GDB's own tree: a file there has the path that it has in GDB.

* [Makefile](Makefile): downloads GDB 18.1, checks it, unpacks it, adds the files below and builds the debugger into `build/`.
* [alm-gdb.patch](alm-gdb.patch): the changes to the files of GDB, BFD and opcodes that all of their targets share.
* [bfd/cpu-alm.c](bfd/cpu-alm.c): the architecture `alm` in BFD.
* [bfd/elf32-alm.c](bfd/elf32-alm.c): the ELF format `elf32-alm`, which reads the files of clang, `ld.lld`, TinyCC and the assembler, and applies the relocations of an object file as `ld.lld` does.
* [include/elf/alm.h](include/elf/alm.h): the numbers of the relocations: `R_ALM_NONE`, `R_ALM_32`, `R_ALM_LO16`, `R_ALM_HI16` and `R_ALM_REL16`.
* [opcodes/alm-dis.c](opcodes/alm-dis.c): the disassembler, which prints an instruction as `llvm-objdump -d` does and a word that is no instruction as `.word` and its value.
* [opcodes/alm-opc.c](opcodes/alm-opc.c) and [include/opcode/alm.h](include/opcode/alm.h): the table of instructions, written from [../asc2-emulated/asc.h](../asc2-emulated/asc.h) by [tools/gen-opc.py](tools/gen-opc.py).
* [gdb/alm-tdep.c](gdb/alm-tdep.c) and [gdb/alm-tdep.h](gdb/alm-tdep.h): the architecture `alm` in GDB: its registers, its breakpoint, the frames of functions and of the kernels' traps, the values that functions return and the calls that GDB makes in a program.
* [gdb/features/](gdb/features/): the target description of the debug interface, copies of [../asc2-tools/gdbstub/](../asc2-tools/gdbstub/) made by its `copy-xml.sh gdb`, and the C files that `make features` makes of the three features.
* [test/disasm/](test/disasm/): the check of the disassembler and the relocations.
* [test/session.sh](test/session.sh) and [test/session/](test/session/): sessions of the debugger against the emulator's debug server.
* [test/matrix.sh](test/matrix.sh) and [test/matrix/](test/matrix/): the debug matrix, GDB and LLDB on each debug server with the same short session, and [test/console.py](test/console.py), which boots Rach2 with its debug server and puts its console on a TCP port.
* [COPYING3](COPYING3): the license of GDB, the GNU General Public License, version 3. Our files and [alm-gdb.patch](alm-gdb.patch) are under it, version 3 or later, as a port into GDB must be.

## Building

```bash
make
```

The build needs Make, a C and a C++17 compiler, GMP, MPFR, ncurses, `curl`, `tar` with xz, `patch`, `shasum` or `sha256sum`, and `makeinfo` of texinfo. `CC` and `CXX` select the host compilers. `HOST_CC` and `HOST_CXX` override the complete commands for a package build. It uses ccache when the computer has it. `makeinfo` makes the manual of BFD again, since the patch changes `bfd/archures.c` and `bfd/targets.c`, which parts of that manual are made from. On a computer without it, such as a Mac, the build stops at `doc/bfd.info` with `Error 127`; `make MAKEINFO=true` builds the debugger without making the manuals.

* The archive `gdb-18.1.tar.xz` comes from `ftp.gnu.org`, or through `ftpmirror.gnu.org` when that gives nothing, 25 MB, into `build/dist/`. The build checks it against its SHA-256.
* The sources are unpacked into `build/gdb-18.1/`, and [alm-gdb.patch](alm-gdb.patch) is applied to them. The patch changes each `configure` and `bfd-in2.h` with the file it is made from, since GDB's tree remakes them only in maintainer mode.
* [bfd/](bfd/), [opcodes/](opcodes/), [include/](include/) and [gdb/](gdb/) are copied over the unpacked tree. This step runs on every `make`, so a changed file reaches the build.
* `configure` sets up the build in `build/obj/` with Alm as its only target, and `make` compiles the debugger alone with 4 jobs. `make JOBS=8` changes the number. The simulator, `gdbserver`, the assembler, the linker, the binary tools, Python and Guile are left out.
* The debugger is installed into `build/`: the program is `build/bin/alm-elf-gdb`, and its own files are in `build/share/gdb/`.

`build/` takes 1.2 GB, and `make clean` removes it with the archive in it. The first build takes 3 minutes with 4 jobs on a computer with 32 threads; with the object files in ccache, the same build takes half a minute. `make DIST=directory`, or `DIST` in the environment, takes the archive from a directory that holds it already, and ccache keeps its cache where `CCACHE_DIR` says, so several clones on one computer can share both.

## Opening a Program

GDB takes the architecture `alm` from the machine of the ELF header, `EM_ALM`, `0xA5C2`. From [asc2-project/](../), after `make -C asc2-tests c-suite`, this command shows it and lists the sections of the program with their addresses:

```bash
asc2-gdb/build/bin/alm-elf-gdb -batch -ex 'file asc2-tests/build/c/calls.elf' -ex 'show architecture' -ex 'info files'
```

## Debugging a Program

A server of the debug interface, [../asc2-tools/gdbstub/debug-interface.md](../asc2-tools/gdbstub/debug-interface.md), runs the program, and GDB connects to it with `target remote` and runs it with `continue`, never `run`. The emulator's server, `asc_gdb`, holds the machine at reset until GDB lets it go. GDB can start it through a pipe, from [asc2-project/](../) after `make -C asc2-tools/gdbstub`:

```bash
asc2-gdb/build/bin/alm-elf-gdb prog.elf -ex 'target remote | asc2-tools/gdbstub/asc_gdb prog.bin'
```

GDB reads the symbols and the debug information of the ELF; the server runs the firmware image made of it by `asc_elf2fw`, which keeps no debug sections. The end of the program is a stop, not an exit: GDB reports the park of the CPU as `SIGTRAP`, and the registers can still be read there.

## Registers

GDB takes the registers from the target description that the server sends, `target.xml` with its three features. A server that sends none gets the same description built in. The numbers are those of the debug interface, which are also GDB's numbers, the numbers of the remote protocol and the DWARF numbers of clang:

| Number | Register | Type |
|---|---|---|
| 0 to 7 | `r0` to `r7` | signed 32-bit word |
| 8 | `fp` | data pointer |
| 9 | `sp` | data pointer, the stack pointer of GDB and of the mode in effect |
| 10 | `lr` | code pointer |
| 11 | `ip` | code pointer, the program counter of GDB |
| 12 | `flags` | the flags C, Z, S, O, I and U |
| 16 to 24 | `cr0` to `cr8` | the control registers, with their bits as fields |
| 25 | `ksp` | data pointer, the stack pointer of kernel mode |
| 32 to 34, 36 to 38 | `w0` to `w2`, `x0` to `x2` | the rows of the AI accelerator, four signed bytes each |

`info registers` shows the core registers, and `info all-registers` all of them; `info registers system` and `info registers vector` show the control registers and the AI accelerator's. GDB neither saves nor restores `cr7` and `cr8`, whose writes the server refuses.

## Frames

The stack grows down. A function's frame is the one of clang, GCC and TinyCC ([../asc2-llvm/Readme.md](../asc2-llvm/Readme.md)): `push lr`, `push fp`, `mov sp fp`, so the caller's `fp` is at `0(fp)` and the return address at `4(fp)`. GDB finds a caller's frame with the first of these that knows the frame:

* The call frame information of the compilers in `.debug_frame`, at every instruction of a function compiled with `-g` or `-funwind-tables`, or of assembly with `.cfi_` directives.
* The trap frames of the two kernels, known by the symbols of their entry code: `isr_entry` and `isr_exit` of Rach2's [sys/isr_handler.s](../asc2-rach2/sys/isr_handler.s), and `handle_exception`, `handle_int`, `handle_irq`, `ret_from_fork_asm`, `ret_from_trap` and `_restore_registers` of Linux's [arch/alm/kernel/entry.S](../asc2-linux/linux/arch/alm/kernel/entry.S). A symbol counts only for code that does what it names: from an entry, the code saves the whole frame, with `cr1` in the slot of `ip` and `cr4` in the one of the flags; from a symbol where the frame is whole, it takes the frame off the stack and reaches `iret`. A C function of the same name is unwound as any other. GDB follows the entry code from its symbol to the frame's address to see how much of the frame it has saved, and takes each register of the interrupted code from its slot, `isr_params_t` of Rach2 or `struct pt_regs` of Linux, or from the register itself while the slot is not written: `ip` from `cr1` and the flags from `cr4`. The interrupted `sp` is the user's stack pointer when the saved flags have U, and the address above the frame when the trap came in kernel mode. With a server that sends no control registers, the interrupted `sp` is `<not saved>` until the entry has saved the flags, and the interrupted frame is not found until it has saved `ip`. `bt` shows the trap as `<signal handler called>`, and goes on into the interrupted function.
* The prologue analyser and the frame chain, for the rest. The analyser follows `sp` through the pushes and the changes of `sp` by a known amount: the prologue of clang and TinyCC, with `sr` of `r4`-`r7` after `mov sp fp`; GCC's, with `push` of `r4`-`r7` after `mov sp fp`, the first at `-4(fp)`; and code of assembly that pushes registers after `push fp` and never sets `fp`, such as Rach2's `keep_registers`. In the innermost frame, and in one that a trap or a call of GDB has interrupted, it reads how much of the prologue has run, or whether `pc` is in an epilogue: the pops of `r4`-`r7` and `add N sp`, then `pop fp`, `pop lr` and `ret`. A function that does not start with `push lr` keeps its return address in `lr`. In the body of a function the frame chain gives the caller, and the saves of `r4`-`r7` give their slots. A function of assembly that calls another needs `.cfi_` directives or the standard frame, `push lr`, `push fp` and `mov sp fp`, since without either a backtrace stops at it; so does one that pushes `lr` and never sets `fp`, for a backtrace from between the end of its prologue and its epilogue.

A call changes `r0`-`r3` and the flags, so in an outer frame GDB shows them as `<not saved>`. `break` places a breakpoint after the prologue, at the second line of the function as the line table gives it.

## Values and Calls

A scalar of up to 8 bytes is returned in `r0`, and its high word in `r1`; one narrower than 4 bytes is extended to 32 bits by its type, also when `return` writes it. A word of the result that the server cannot read, such as `r1` reported unavailable, makes `finish` show the value as `<unavailable>`. A structure, a union, an array or a complex number goes to a place whose address the caller passes as a hidden first argument, the lowest word of the arguments; `finish` reads the address there, at the frame's CFA, when the command is given, and shows the value from that place, so for a function that overwrites its hidden argument it shows the place that the argument held at that time.

`call` and `print` of a function call it as clang does: every argument goes on the stack in whole 4-byte words, the first at the lowest address, as if pushed from the last to the first; a 64-bit value is two words, its low word first, with no alignment of 8; a structure is copied in place; a `char` or a `short` is extended to 32 bits. A structure that the function returns goes to a place that GDB makes on the stack, whose address goes before the arguments. The function returns to GDB's breakpoint at the program's entry through `lr`. The stack is kept in 4-byte words.

The breakpoint is the word `0x000000ff`, which is no instruction. The servers keep their breakpoints themselves, so GDB writes it into memory only for kgdb.

## Checking

From [asc2-project/](../), after `make -C asc2-tests c-suite` and with LLVM built in `asc2-llvm/build/`:

```bash
make -C asc2-gdb/test/disasm check
```

* `opc` runs `tools/gen-opc.py --check`, which fails when the table of instructions differs from what [asc.h](../asc2-emulated/asc.h) gives. It reads the names of the registers by the encodings of their rows, and stops at a row of a table that it cannot read. After a change to the instructions of [asc.h](../asc2-emulated/asc.h), `python3 asc2-gdb/tools/gen-opc.py` writes the table again.
* `c` and `asm` compare `x/i` of GDB with `llvm-objdump -d` over every executable section of the ELFs of the C suite, named by `C_TESTS` of [asc2-tests/Makefile](../asc2-tests/Makefile), and of the programs of [asc2-tests/asm](../asc2-tests/asm), and print the number of instructions, of words that are no instruction and of differences. Each side must print every four-byte address of a section. A difference, a missing ELF or a file with no instruction fails the check.
* `reloc` builds [test/disasm/reloc.c](test/disasm/reloc.c) with `clang -g -c` and reads a variable, a function and a line of the unlinked object in GDB. The DWARF of an object holds 0 where an address goes, so the right addresses come only through the relocations. It then links [words.s](test/disasm/words.s), whose jumps go backward and forward across sections, whose call to an undefined weak function goes to the next instruction and whose `li` takes addresses with addends, with `ld.lld`, and `test/disasm/relocate`, a program on the GDB build's `libbfd`, relocates the object with its sections at the same addresses: every word must agree, with no relocation refused. [errors.s](test/disasm/errors.s) holds a misaligned jump and one out of range, which `ld.lld` and BFD must each refuse.

[test/session.sh](test/session.sh), run after `make` and with LLVM built, runs `copy-xml.sh --check gdb` and sessions of the debugger against `asc_gdb`, and compares each one's output with its expected file in [test/session/](test/session/):

* [frames.c](test/session/frames.c) with [frames.s](test/session/frames.s), built by clang with `-g` at `-O0` and at `-O2`, under [frames.gdb](test/session/frames.gdb): the registers at reset, a breakpoint, `bt` through three frames with their arguments, `finish` with the value, `print` of a local, a global, a structure and an array, `step`, `next` and `until`, a narrow value written by `return`, `finish` with a structure, `bt` from the first instruction of a C function named `handle_irq`, from three pushes into `keep_registers` and from `weigh` through two frames of GCC with their own `r4`-`r7`, `call` of functions with three arguments, with a structure and with a 64-bit result, and the park at the end;
* the same builds under [steps.gdb](test/session/steps.gdb), from `main` to the park one instruction at a time with each frame's backtrace and registers, once with all the unwinders and once without the call frame information's: the two walks must print the same, and at the first instruction of `inner` GDB's log must show the call frame information unwinding the frames of C in the first walk and the prologue analyser in the second;
* [traps.c](test/session/traps.c) with [traps.s](test/session/traps.s), whose entry of a system call is Linux's, under [traps.gdb](test/session/traps.gdb): the registers of the program in user mode at each instruction of the entry, and its sp, the user's; and under [traps-core.gdb](test/session/traps-core.gdb) with the description of [core.xml](test/session/core.xml), which has no control registers: no interrupted sp before the entry has saved the flags;
* [longjmp.c](test/session/longjmp.c), built by clang with `-g` at `-O0` and at `-O2`, under [longjmp.gdb](test/session/longjmp.gdb): `bt` right after `__builtin_longjmp` has loaded the `fp` of the function it jumps to, which must go on through the two frames that the jump passes to `main` with the argument `buf` of the function that jumps at the value it had before the load, and after it has loaded `sp`, which must end at the function that jumps, where GDB finds no frame base for `buf`;
* [unavailable.c](test/session/unavailable.c), built by clang with `-g` at `-O2`, under [unavailable.gdb](test/session/unavailable.gdb) through [unavailable.py](test/session/unavailable.py), a proxy that reports `r1` unavailable: `finish` from a function that returns a 64-bit value must show it as `<unavailable>`, not with a high word of 0;
* Rach2, built by clang with `-g` at `-O2`, under [rach2.gdb](test/session/rach2.gdb): a stop in the timer's handler at an interrupt taken in kernel mode, and `bt` through the trap frame of `isr_entry` into the interrupted function; and under [rach2-user.gdb](test/session/rach2-user.gdb), a stop there at an interrupt taken in user mode, with the program's sp.

```text
passed: copy-xml.sh --check gdb: the description in gdb/features/ is current
passed: frames.c at -O0: breakpoint, bt, finish, print, step, next, until, return, frames of GCC and of assembly, call
passed: frames.c at -O2: breakpoint, bt, finish, print, step, next, until, return, frames of GCC and of assembly, call
passed: frames.c at -O0: the prologue analyser and the frame chain unwind as the call frame information does at each of 388 steps
passed: frames.c at -O2: the prologue analyser and the frame chain unwind as the call frame information does at each of 280 steps
passed: traps.c: Linux's entry of a system call made in user mode
passed: traps.c with the core registers alone: no interrupted sp before the flags are saved
passed: longjmp.c at -O0: bt and buf after the longjmp has loaded fp and after it has loaded sp
passed: longjmp.c at -O2: bt and buf after the longjmp has loaded fp and after it has loaded sp
passed: unavailable.c at -O2: finish shows a 64-bit result as unavailable when r1 is
passed: Rach2 at -O2: bt from the timer's handler through the trap frame into the interrupted function
passed: Rach2 at -O2: the interrupted sp of a trap in user mode
```

Each session must end with GDB's success within its deadline as well as print its expected file. The builds and the outputs are in a folder of their own under `build/tmp/`, which the script removes when it exits, also on a signal; it prints the difference of a failed check first. After an intended change of the output, such as a new compiler, compare the new output with the old line by line before it replaces the expected file.

[test/matrix.sh](test/matrix.sh), run from `asc2-gdb/` after `make` and with LLVM built by `make` and `make lldb`, [asc2-gcc](../asc2-gcc), [asc2-qemu](../asc2-qemu) and the root file system of [asc2-linux](../asc2-linux), `make -C rootfs` there, which builds musl, runs GDB and LLDB on each debug server with the same short session, `break`, `bt`, `print`, `step`, `finish` and `x/4i`, and compares each cell's output with its expected file in [test/matrix/](test/matrix/). The firmware of [matrix.c](test/matrix/matrix.c) is built by clang and by GCC at `-O2` and runs on `asc_gdb` and in `qemu-system-alm`; the kernels of [asc2-linux/test/kgdb/build.sh](../asc2-linux/test/kgdb/build.sh), one built by clang and one by GCC, run in `qemu-system-alm` and under kgdb in `asc_gdb_8m`; [matrix.c](test/matrix/matrix.c) built by clang with musl runs under `qemu-alm -g`. The script checks each kernel's debug sections, its kgdb options and the kernel on its disks first. A second table debugs Rach2 through its own debug server on the console: the kernel, built with `GDB_SERVER=1` by clang and by GCC with its disk of programs, runs in `asc_gdb` and in `qemu-system-alm`, and [console.py](test/console.py) puts the console on a TCP port once the kernel waits for a debugger. Its session, [rach2.gdb](test/matrix/rach2.gdb) or [rach2.lldb](test/matrix/rach2.lldb), starts the shell with `monitor exec ish` and loads its symbols (`exec`), breaks at the shell's `main` (`user`) and in the kernel's `parse_path` (`break`), and takes `bt`, `print`, `step`, `finish` and `x/4i` there; `write` writes a byte of the kernel's memory and one of the shell's text, each put back, and then a word of the boot ROM, which the server refuses; and `shell` continues to the shell's prompt, where [console.py](test/console.py) presses Ctrl-C. TinyCC writes stabs with `-g`, not DWARF, so no cell runs a Rach2 of TinyCC. Last, [walk.gdb](test/matrix/walk.gdb) steps the clang firmware one instruction at a time through `outer`, `middle` and `inner` with a backtrace at each. A part of a cell is `ok` when it equals its part of the expected file, `n/a` for an operation that the script's `UNSUPPORTED` lists for the server, and `DIFF` otherwise; the script then prints the difference after the table. It takes about four minutes and prints:

```text
passed: the clang kernel: the debug sections and kgdb, built by clang version 23.1.6, and Image on both disks
passed: the gcc kernel: the debug sections and kgdb, built by GCC: (GNU) 16.2.0, and Image on both disks
passed: Rach2 of clang: the debug sections of the kernel and of the shell
passed: Rach2 of gcc: the debug sections of the kernel and of the shell
debugger server    program      connect break   bt      print   step    finish  x/4i    end     result
gdb      asc_gdb   clang        ok      ok      ok      ok      ok      ok      ok      ok      passed
...
lldb     qemu-alm  musl-clang   ok      ok      ok      ok      ok      ok      ok      ok      passed

debugger server    program      connect exec    user    break   bt      print   step    finish  x/4i    write   shell   end     result
gdb      asc_gdb   rach2-clang  ok      ok      ok      ok      ok      ok      ok      ok      ok      ok      ok      ok      passed
...
lldb     qemu      rach2-gcc    ok      ok      ok      ok      ok      ok      ok      ok      ok      ok      ok      ok      passed
passed: GDB unwinds at every instruction of outer, middle and inner at -O2
matrix: every cell and the walk passed
```
