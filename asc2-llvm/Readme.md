Alm in LLVM
===========

This directory contains the Alm target of LLVM: the files that add Alm to clang, to the tools of LLVM, to the linker `ld.lld` and to the debugger `lldb`. Alm is the instruction set of the Almurut II SoC, the chip of ASC2, the AUCA Simple Computer 2. With this target clang compiles C at `-O2` for Alm and builds Linux, musl and the neural networks of the platform, and it builds the kernel Rach2 and its programs smaller and faster than TinyCC does. The overview of the whole platform is in [../Readme.md](../Readme.md).

LLVM is 2.6 GB of sources, so the directory holds only what is ours. The build takes the rest from the release of LLVM.

* [Makefile](Makefile): downloads LLVM 23.1.6, checks it, unpacks it, adds the files below and builds everything into `build/`; `make lldb` builds the debugger into `build-lldb/`.
* [alm-llvm.patch](alm-llvm.patch): the changes to the files of LLVM that all of its targets share.
* [llvm/lib/Target/Alm/](llvm/lib/Target/Alm/): the target: its instructions and registers, its assembler and disassembler, and its code generator.
* [clang/](clang/): the C types and macros of Alm, its rules for passing values, and its driver.
* [lld/ELF/Arch/Alm.cpp](lld/ELF/Arch/Alm.cpp): the relocations of Alm in the linker and its thunks.
* [lldb/source/Plugins/ABI/Alm/](lldb/source/Plugins/ABI/Alm/): the plugin that tells `lldb` the ABI of Alm: the roles of its registers, how to find a caller's frame, and where a function's result is.
* [lldb/source/Plugins/UnwindAssembly/Alm/](lldb/source/Plugins/UnwindAssembly/Alm/): the plugin that reads a function's code and tells `lldb` where the frame is at each of its instructions.
* [test/](test/): the tests of the target, each a script that prints a line for each check.

The four directories `llvm/`, `clang/`, `lld/` and `lldb/` repeat the layout of LLVM's own tree: a file there has the path that it has in LLVM.

## Building

```bash
make
```

The build needs Make, a C++17 compiler, CMake, Ninja, Python 3, `curl`, `tar` with xz, `patch`, and `shasum` or `sha256sum`. It uses ccache and the linker `ld.lld` when the computer has them.

* The archive `llvm-project-23.1.6.src.tar.xz` comes from the releases of `llvm/llvm-project` on GitHub, 180 MB, into `build/dist/`. The build checks it against its SHA-256.
* The sources are unpacked into `build/llvm-project-23.1.6.src/`, and [alm-llvm.patch](alm-llvm.patch) is applied to them.
* [llvm/](llvm/), [clang/](clang/), [lld/](lld/) and [lldb/](lldb/) are copied over the unpacked tree. This step runs on every `make`, so a changed file of the target reaches the build.
* CMake configures a release build with assertions and with Alm as its only target, and Ninja compiles it with 4 jobs. `make JOBS=8` changes the number.

The programs are in `build/bin/`:

* `clang`: the C compiler of LLVM
* `ld.lld`: the linker
* `llvm-ar`, `llvm-nm`, `llvm-objcopy`, `llvm-objdump`, `llvm-readelf`, `llvm-strip`: the tools for object files and libraries
* `llc`: the code generator alone, from LLVM's intermediate representation to assembly
* `llvm-mc`: the assembler alone
* `llvm-dwarfdump`: the printer of the debugging information in an object file
* `FileCheck`, `not`: the programs that the tests of LLVM are written with
* `llvm-ranlib`: the writer of the index of symbols of a library, which the build of libgcc in [../asc2-gcc/](../asc2-gcc/) calls

These are the programs that a build of the Linux kernel with `LLVM=1` calls, those that tests of a target are written with, and the one that GCC needs besides. `make TOOLS="opt llvm-reduce"` builds other programs of LLVM by their names.

LLVM and clang are linked once, into the libraries `libLLVM` and `libclang-cpp` in `build/lib/`, and the programs load them from there. A change of the target links LLVM once, into its library, and not into every program.

Alm is the target that the programs take when none is named: `build/bin/clang` and `build/bin/clang --target=alm` are the same compiler.

`make clean` removes `build/` with the archive in it, and `build-lldb/`.

`build/` takes 3.8 GB. The first build compiles 3200 files: 49 minutes with 4 jobs on a computer with 32 threads that shared them with other work. With the object files in ccache, the same build takes half a minute. `make DIST=directory`, or `DIST` in the environment, takes the archive from a directory that holds it already, and ccache keeps its cache where `CCACHE_DIR` says, so several clones on one computer can share both.

## Debugger

```bash
make lldb
```

`make lldb` builds the debugger `lldb` into `build-lldb/bin/` from the same unpacked tree, in a build of its own so that `make` does not build LLDB. It needs libxml2 with its headers, by which `lldb` reads the description of the registers that a GDB server sends. It builds no Python, Lua or libedit into `lldb` and none of LLDB's tests.

`build-lldb/llvm-project-23.1.6.src` is a link to `build/llvm-project-23.1.6.src`, so that both builds compile each file of LLVM by the same relative path and ccache gives the one build the object files of the other.

[lldb/source/Plugins/ABI/Alm/](lldb/source/Plugins/ABI/Alm/) tells `lldb` the ABI of Alm:

* The roles of the registers, which a server's description does not give: `ip` is the program counter, `sp` the stack pointer, `fp` the frame pointer, `lr` the return address and `flags` the flags. No register holds an argument, since every argument goes on the stack. `r0`-`r3`, `lr` and `flags` are those that a call may change. The DWARF numbers are those that clang gives the registers, `r0`-`r7`, `fp`, `sp`, `lr`, `ip` and `flags` 0 to 12, `cr0`-`cr8` 16 to 24, `w0`-`w2` 32 to 34 and `x0`-`x2` 36 to 38, the numbers of the debug interface (`../asc2-tools/gdbstub/debug-interface.md`).
* How to find a caller's frame when nothing better is known: at the first instruction, the caller's `sp` is `sp` and the return address is in `lr`; after the prologue, the frame chain gives them, the caller's `fp` at `fp`, the return address at `fp` + 4 and the caller's `sp` at `fp` + 8. These plans do not know where a function keeps `r4`-`r7`, so `lldb` shows them as unavailable in the frames above it.
* Where a function's result is, which `finish` prints: a number or a pointer of up to 4 bytes in `r0`; a `long long` or a `double` with its lower half in `r0` and its upper half in `r1`; a structure, a union or a complex number at the place whose address the caller passed as the hidden first argument, the word at `sp` when the function has returned.

[lldb/source/Plugins/UnwindAssembly/Alm/](lldb/source/Plugins/UnwindAssembly/Alm/) reads the code of a function and makes a plan with a row for each instruction that changes the frame. It knows the frame that clang builds: `push lr`, `push fp` and `mov sp fp`, then the change of `sp`, the stores of `r4`-`r7` to their slots below `fp`, and at each epilogue the loads of `r4`-`r7`, `mov fp sp`, `pop fp`, `pop lr` and `ret`. It knows GCC's too, which pushes `r4`-`r7` right after `mov sp fp`, the first at `-4(fp)`, before it makes room for the locals, and loads them from those slots at the epilogue. A function that does not begin with `push lr` keeps its return address in `lr`. A word that breaks the pattern of the prologue ends it, and a load of `r4`-`r7` belongs to an epilogue only when it reads the register's own slot and a run of such loads ends at `mov fp sp`.

`lldb` unwinds the innermost frame by this plan, the function compiled with `-g` too, since the `.debug_frame` that clang writes describes the prologue and not the epilogues, and a stop in an epilogue would find the frame already taken down. The frames above it are stopped at a call, and `lldb` unwinds them by `.debug_frame`, which clang writes with `-g`, then by the profiler's plan, and last by the ABI's two plans.

`expression` runs in LLDB's own interpreter: it reads variables, the members of structures and the elements of arrays, and computes with them. It does not call a function of the program, since the plugin sets up no call and `lldb` puts no code into the machine; an expression with a call fails with an error. `lldb` opens a program of Alm, prints its sections and symbols, and disassembles it:

```bash
build-lldb/bin/lldb -b -o 'target create program.elf' -o 'disassemble -n main'
```

`lldb` finds a function by the symbol table of the program. `tcc` writes the symbol table into a program only with `-g`; `clang` and `ld.lld` write it unless told to strip it.

A program runs under `lldb` on the emulator's debug server, `asc_gdb` of [../asc2-tools/gdbstub/](../asc2-tools/gdbstub/), which waits at the reset. `lldb` reads the program's symbols and debugging information from the ELF, connects with `gdb-remote` and runs the program with `continue`, never `run`:

```bash
../asc2-tools/gdbstub/asc_gdb -g 1234 program.bin &
build-lldb/bin/lldb -o 'target create program.elf' -o 'gdb-remote 1234'
```

[test/lldb/session.sh](test/lldb/session.sh) checks such sessions. clang compiles [test/lldb/frames.c](test/lldb/frames.c) at `-O0` and at `-O2` with `-g`, and [test/lldb/chain.c](test/lldb/chain.c) without it, so that its function `relay` has no call frame information; it assembles [test/lldb/leaf.s](test/lldb/leaf.s), a function that keeps no frame, and [test/lldb/gcc.s](test/lldb/gcc.s), whose functions build their frames as GCC does and have no call frame information. For each level, `asc_gdb` serves the image and `lldb -b` runs [test/lldb/session.lldb](test/lldb/session.lldb) against it: every register with `register read --all`, the roles of the registers, breakpoints by name and by file and line, `bt` through three frames of C, `bt` at each instruction of the prologue and of an epilogue of `relay` and of `leaf`, `frame variable` of a local, a structure and an array, `expression` of a member and of arithmetic, `step`, `next`, `finish` with the result of a function that returns an `int`, a `long long` with a high word that is not zero and a structure, `disassemble -f`, an expression with a call, which fails, and the program's end. At `-O2` a third session runs [test/lldb/refuse.lldb](test/lldb/refuse.lldb) through [test/lldb/refuse.py](test/lldb/refuse.py), a proxy that refuses the read of `r1`, and `finish` from the function that returns a `long long` must print no result. A fourth session runs [test/lldb/gcc.lldb](test/lldb/gcc.lldb) on the image of `gcc.s`: the plan that the profiler makes of a frame of GCC, and `r4`-`r7` of every frame in a backtrace from a function that the frame of GCC calls and at each instruction of its epilogue, where the caller's values come from the slots that the frame of GCC pushed them to. The output of each session, with the server's port written as `PORT`, the folder of the run as `TMP` and the folder of the clone as `.`, must equal `frames-O0.expect`, `frames-O2.expect`, `refuse.expect` or `gcc.expect` in `test/lldb/`, and `lldb` must exit with 0 within its time bound. The files of a run are in a folder of their own under `build/tmp`, removed on exit and on a signal.

`build-lldb/` compiles 4800 files, 3900 of them through ccache. After `make`, the first `make lldb` compiles the 900 files of LLDB: under 4 minutes with 16 jobs on the build host. With all of them in ccache, it takes 22 seconds.

## Names of Alm in LLVM

| What | Name |
|---|---|
| Architecture of the target triple | `alm`, as in `--target=alm` and `-mtriple=alm` |
| Target triple of a program for Linux | `alm-linux` |
| Machine in the ELF header | `EM_ALM`, `0xA5C2`; `llvm-readelf` prints `Alm` |
| File format in `llvm-objdump` and `llvm-objcopy`, and `OUTPUT_FORMAT` of a linker script | `elf32-alm` |
| Emulation of the linker, `ld.lld -m` | `elf32alm` |
| Macro of the compiler | `__alm__` |

The machine number and the relocations are those of [../asc2-emulated/asc.h](../asc2-emulated/asc.h), so the object files of clang, of TinyCC in [../asc2-tcc/](../asc2-tcc/) and of the assembler in [../asc2-assembler/](../asc2-assembler/) are of one kind. A relocation record carries its addend.

| Relocation | Number | Value |
|---|---|---|
| `R_ALM_NONE` | 0 | none |
| `R_ALM_32` | 1 | a 32-bit word in data: S + A |
| `R_ALM_LO16` | 2 | the immediate value of `li`: the lower 16 bits of S + A |
| `R_ALM_HI16` | 3 | the immediate value of `lih`: the upper 16 bits of S + A |
| `R_ALM_REL16` | 4 | the immediate value of a jump or `call`: (S + A - P) / 4, in 16 bits with a sign |

S is the address of the symbol, A the addend, and P the address of the instruction.

The data layout is `e-m:e-p:32:32-i64:64-a:0:32-n32-S32`: the low byte first, the symbol names of ELF, pointers of 32 bits, `long long` aligned to 8 bytes as TinyCC aligns it, registers of 32 bits, and a stack kept in 4-byte words.

## Patch

A target of LLVM is a directory of its own, but a few tables that all targets share must name it. [alm-llvm.patch](alm-llvm.patch) adds Alm to them, and to the code generator one question that a target may answer:

* In LLVM: the architecture `alm` of a triple and its data layout, the machine `EM_ALM` and the relocations in `ELFRelocs/Alm.def`, their names for the tools that print and copy object files, and the list of functions that the code generator may call in the runtime library.
* In clang: the choice of the files in [clang/](clang/) for the triple.
* In `ld.lld`: the choice of [lld/ELF/Arch/Alm.cpp](lld/ELF/Arch/Alm.cpp) for the machine, the names `elf32alm` and `elf32-alm`, and the call of `addThunkAlm` for a call that does not reach its target.
* In LLDB: the architecture `alm` with the machine `EM_ALM`, the word `0x000000ff` that `lldb` writes for a breakpoint, an opcode that the CPU refuses, and the directories of the two plugins in the lists of ABIs and of assembly profilers.
* The lists of source files of clang and of `ld.lld`.
* In the code generator: `TargetFrameLowering::getDwarfFrameBaseGaps`, the ranges of a function in which a frame base reached from the CFA is not valid. With such ranges `DW_AT_frame_base` is a location list that leaves them out (`DwarfCompileUnit::addFrameBaseList`). Alm's are the jumps of `__builtin_longjmp`.

The patch is in the format of `diff -u` with the prefixes `a/` and `b/`. To change a shared file, unpack the archive twice, change one copy and write the difference with `diff -u`. After a change of the patch, `make` unpacks the sources again and compiles everything.

## Target

[llvm/lib/Target/Alm/](llvm/lib/Target/Alm/) is laid out as the other targets of LLVM are:

* `Alm.td` and the other `.td` files describe the registers, the instructions with their encodings and syntax, the calling convention and the patterns of the code generator. TableGen, a program of LLVM, turns them into tables in C++ during the build. [Instructions](#instructions) below says how they are written.
* `TargetInfo/` registers the target under its name.
* `MCTargetDesc/`, `AsmParser/` and `Disassembler/` are the assembler: the encoder, the object file writer, the printer of instructions, the parser and the disassembler.
* The files beside `Alm.td` are the code generator: instruction selection (`AlmISel*`), stack frames, registers and instructions (`AlmFrameLowering`, `AlmRegisterInfo`, `AlmInstrInfo`), the printer of functions (`AlmAsmPrinter`), the long calls of a long function (`AlmLongCalls`) and the object that joins them (`AlmTargetMachine`, `AlmSubtarget`).
* [llvm/lib/Target/Alm/CMakeLists.txt](llvm/lib/Target/Alm/CMakeLists.txt) lists the files and the tables.

The code in the three directories follows the style of LLVM, since it is compiled as a part of it.

## Instructions

Three files hold the machine as [../asc2-emulated/asc.h](../asc2-emulated/asc.h) defines it, and the encoder, the printer, the parser, the disassembler and the instruction selector are all made from them.

* `AlmRegisterInfo.td`: the registers with their numbers. `GPR` is the class of the eleven that hold the values of a program: `r0`-`r7`, `fp`, `sp` and `lr`. `flags`, `ip`, the control registers `cr0`-`cr8` and the registers of the AI accelerator, `w0`-`w2` and `x0`-`x2`, are in classes that the compiler puts no value in.
* `AlmInstrFormats.td`: the fields of the instruction word, one class for each format of `cpu_inst_fmt`, with the same name: `FmtAB` is `CPU_FMT_AB`.
* `AlmInstrInfo.td`: the kinds of operands, and one definition for each row of `INST_ENC_TABLE`, in its order, with the opcode, the operands and the mnemonic.

A definition has the name of its instruction in `cpu_mnem_code`. Where a mnemonic has several forms, letters after the name tell the operands: `r` for a register, `i` for an immediate value, `m` for memory.

| Assembly | Definition |
|---|---|
| `add r1 r2` | `ADDrr` |
| `add 4 r2` | `ADDri` |
| `mov r1 r2`, `li 4 r2` | `MOV`, `LI` |
| `mov cr2 r0`, `mov r0 cr3` | `MFC`, `MTC` |
| `mov w0 r0`, `mov r0 w0` | `MFA`, `MTA` |
| `lr 8(fp) r0`, `sr r0 8(fp)` | `LRm`, `SRm` |
| `push r0`, `push 4` | `PUSHr`, `PUSHi` |
| `jmp r0`, `jmp label` | `JMPr`, `JMPi` |
| `je r0`, `je label`, `sete r0` | `JEr`, `JEi`, `SETEr` |

`LI32` is `li` with a number that does not fit into 16 bits. The machine has no such instruction: the assembler writes `li` with the lower half of the number and `lih` with the upper half, as `asa` does.

The syntax is that of the assembler in [../asc2-assembler/](../asc2-assembler/), and a file of `asa` gives the object file that `asa` gives. There are a few things to know:

* A number is printed in decimal, and in hexadecimal with the option `--print-imm-hex` of `llvm-mc` and `llvm-objdump`.
* The target of a jump or a call may be a number, which `asa` does not take: the distance in bytes from the instruction to its target, a multiple of 4. `jmp -8` jumps two instructions back.
* A name that is a register is the register. A symbol with such a name, as a global of C named `fp`, is written in quotes: `li "fp" r0`, `"fp":`. The compiler prints it so.
* `.byte`, `.short` and `.long` take a value and a count, as in `asa`, or a list of values parted by commas, as in LLVM.
* The rest is LLVM's syntax for ELF, which the kernel's `.S` files use: comments in `/* */` and after `//` besides `#`, numbers in parentheses as the C preprocessor leaves them, as `li (0x10 | 0x01) r2` and `lr (4 + 4)(sp) r0`, `.weak`, `.macro`, `.pushsection`, `.popsection`, `.balign`, sections with flags, and local labels as `1:` with `jmp 1b`.

The encoder leaves a label to a fixup, and the fixup to a relocation when the label's address is not known in the object file. A jump or a call to a label in its own section, global or not, needs none, as in `asa`; a weak label keeps its relocation. A relocation names the label itself, with the addend in the record and zeros in the field. A label more than 128 KB away in the same section is left to a relocation, and so to a thunk of the linker, only for a `call` and for a `jmp` to the start of a symbol of type function, a tail call; any other jump that far, to a global label too, is refused, since a thunk changes `r3`. `asa` writes no symbol types, so a far tail call needs the LLVM assembler and `.type f, @function`, which the compiler prints. Padding in code is `nop`, so that a program may run through it, and in data zeros. An instruction must start at a multiple of 4 bytes in its section, as in `asa`; one that does not is refused. `llvm-objdump -d` prints the target of a jump as an address.

## Linker

[lld/ELF/Arch/Alm.cpp](lld/ELF/Arch/Alm.cpp) writes the four relocations of the table above into a program and checks the range of `R_ALM_REL16`.

A jump or `call` reaches 32767 instructions forward and 32768 back, 128 KB each way. When a `call`, or a `jmp` to the start of a symbol of type function, a tail call, does not reach its target, the linker places a thunk within its reach and sends the instruction there. The thunk loads the address of the target into `r3` and jumps through it; here, the thunk of the function `far` at `0x80832050`:

```asm
__AlmLongThunk_far:
    li 0x2050 r3
    lih 0x8083 r3
    jmp r3
```

`lr` still holds the return address of the call. No argument and no result is in `r3` at a call (`../asc2-tcc/Readme.md`), so the thunk changes nothing that the function reads. Any other jump that does not reach is reported and gets no thunk: it jumps inside a function, where `r3` may hold a value, and making such a jump long is the work of the compiler. So is a `call` or a `jmp` to an address that is not a multiple of 4.

The linker places a thunk at the start or the end of the section of the call, so a call more than 128 KB from both ends of a long function reaches none, and the link fails with `InputSection too large for range extension thunk`. clang makes each call by name in a function longer than 120 KB a call through `r3`, as the thunk would ([AlmLongCalls.cpp](llvm/lib/Target/Alm/AlmLongCalls.cpp)); the 8 KB left are the room for the thunks. clang counts inline assembly in lines, so code made by `.rept` is not counted. The driver puts each function in a section of its own, `.text.NAME`, as `-ffunction-sections` does, so that the linker can place a thunk between any two functions of an object and many short functions make no section too long ([test/hunt/cases/sections.c](test/hunt/cases/sections.c)); the linker scripts take `.text.*` with `.text`. With `-fno-function-sections`, an object whose `.text` is longer than about 240 KB needs `-mlong-calls`.

The address of a weak function that no file defines is 0, which a jump or `call` in the boot ROM or in RAM does not reach. C tests such a function's address before it calls it, as in `if (f) f ();`, so the call is never made, and the linker sends such a jump or `call` to the next instruction, as it does on ARM and AArch64. `li` of the function's address gives 0, so the test is right.

A firmware image is linked with the script [test/link/firmware.ld](test/link/firmware.ld). It lays the program out as TinyCC's linker does with `-Ttext=0x80800000 -Tdata=0x80001000`: the text in the boot ROM, the data in RAM after the page of the interrupt vector table, `.bss` after the data, and the symbols `_etext`, `_edata` and `_end`:

```bash
make -C ../asc2-tests c-suite
C=../asc2-tests/build/c
build/bin/ld.lld -T test/link/firmware.ld -o calls.elf $C/start.o $C/calls.o $C/calls_asm.o $C/out.o $C/console.o ../asc2-tcc/build/libtcc1.a
../asc2-tools/elf2fw/asc_elf2fw calls.elf calls.bin
```

`-Ttext` and `-Tdata` alone place the two sections, but `ld.lld` then puts `.bss` after the section with the highest address, the text, and loads the ELF headers in a part of their own at 0x10000, which `asc_elf2fw` refuses. `--emit-relocs` keeps the relocations in the program, for the Linux port's `alm-elf2flt`.

A program of rach2 is linked with the script [test/link/program.ld](test/link/program.ld), the layout that TinyCC's linker makes for it: the ELF headers, the text and the read-only data from 0x400000 in one `LOAD` part, and the data and `.bss` from the next page in a second. `ld.lld` with no script starts at 0x10000, puts the read-only data in a part of its own and adds the program headers `PHDR` and `GNU_STACK`. `make clang-rach2` in [../asc2-tests/](../asc2-tests/) builds rach2 and its programs this way, each program with `--strip-all`:

```bash
make -C ../asc2-tests clang-rach2
```

## Code Generator

The code generator turns LLVM's intermediate representation into assembly or an object file. The instruction selector makes machine instructions from it, LLVM's passes schedule them and allocate the registers, and the files of the frames, the registers and the printer lay out the stack frame, move, spill and reload registers, rewrite the branches and print the result.

A function has the frame of [../asc2-tcc/Readme.md](../asc2-tcc/Readme.md):

```asm
    push lr          # the return address, at 4(fp)
    push fp          # the caller's fp, at 0(fp)
    mov sp fp
    sub 24 sp        # the locals, the saved r4-r7, the spills and the arguments of calls
    ...
    mov fp sp
    pop fp
    pop lr
    ret
```

* Every function has `fp`, so the frames can be walked from it. The arguments are at `8(fp)` and up, and the other slots at fixed offsets from `-4(fp)` down, but for the locals of an aligned frame (below).
* With `-g`, the frame base of the debug information is the CFA less 8, which is `fp` from `mov sp fp` to `mov fp sp`. A debugger reaches it through the call frame information, so the arguments and locals keep their values in the prologue, in the epilogue and in a longjmp, where `fp` is not this function's.
* `r4`-`r7` are kept for the caller: a function that uses one saves it after the prologue and restores it before the epilogue. `r0`-`r3` and the flags are the caller's to save.
* The arguments of a call are stored at `sp` and above it, in a place at the bottom of the frame as large as the largest call of the function needs, so `sp` does not move at a call. A function with a variable-sized object moves `sp` itself, and there `sub` takes the place before each call and `add` gives it back after it, in steps of at most 32764 bytes, since `r3` may hold an argument there.
* A frame larger than 32 KB: `sub` takes the size through `r3`, which holds nothing at the start of a function. A slot further than a 16-bit displacement reaches from the register it is counted from, `fp`, or `sp` or `r7` for the locals of an aligned frame (below), is addressed through a register that is free there, with `li` and `lih` of the offset and an `add` of the register the slot is counted from, or, when none is free, through one that the compiler keeps meanwhile in a slot next to `fp`. Above `-O0`, the small slots of such a frame, the spills among them, go next to `fp` and the arrays below them, so most slots take one instruction; at `-O0` LLVM keeps the slots in the order it made them. `add` changes the flags, so between a compare and its jump the address is formed before the compare: before the last instruction that writes C, Z, S and O without reading any of them, so that the flags before it are dead. `adc` and `sbb` write the four flags on every run but read the carry first, and a shift by a count of 0 leaves the flags as they were, so a shift reads them too (`AlmInstrInfo.td`); none of these is such a place. A read marked undef, as the selector marks that of a shift whose flags nothing reads, takes no value and keeps no flags live. When the flags are live on entry to the block, the register the slot is counted from changes after that instruction, or another far slot is reached after it, `push flags` and `pop flags` keep them around the `add` instead, so no far slot is refused, and the registers of the far slots of two instructions are never live at once. One instruction of inline assembly can reach a far slot with each of its memory operands and needs their registers at once; operands that name one slot at one displacement, as the two of `"+m"` on a local do, share a register. So the frame has a slot next to `fp` to keep a register in for each far address that one instruction reaches; each such slot moves the locals 4 bytes farther from `fp`, so the addresses are counted again until the slots cover them. The locals lie within the estimate of the frame below `fp`, but the arguments lie above it where the caller put them, and a structure passed by value lies among them whole, so an argument after a structure of 32 KB, or a field near its end, is far in a small frame too. A memory operand within a displacement of `fp` names the slot directly, as a load does, so assembly that takes all eight registers as inputs still has memory operands in a small frame ([test/codegen/inline-asm-far.ll](test/codegen/inline-asm-far.ll)).
* A local aligned to more than 4 bytes, a `long long` or a `double`, lies at a multiple of its alignment whatever the caller's `sp`: the prologue rounds `sp` down with `and`, and the function reaches its locals from `sp`, the arguments and the saved registers from `fp`. A function that also moves `sp` for a variable-sized object keeps the aligned `sp` in `r7` and reaches its locals from there; `r7` is then reserved and saved for the caller.
* A jump inside a function reaches 128 KB each way. Branch relaxation, the last pass, turns one that does not reach into a jump through a register: `li` and `lih` of the target, then `jmp`. With every register live there, `r3` is pushed before the jump and popped at the target.
* `li` with a number or an address of 32 bits is printed as one line, `li sym r0`, which `asa` and `llvm-mc` write as `li` and `lih`. Into an object file the printer writes the two instructions itself, with the relocations `R_ALM_LO16` and `R_ALM_HI16` for an address.
* The instructions of a block are ordered to keep few values in registers at once, as on AVR (`Sched::RegPressure`), in time linear in the length of the block. LLVM's default order, `Sched::ILP`, took 99 s over a block of 8192 volatile stores across which the value of a call is kept ([test/sched.sh](test/sched.sh)).
* The optimizer's model of what each operation costs is LLVM's, built from the tables of the code generator, with no vector registers, so the vectorizers make no vectors, which Alm does not have.

## Builtins of the AI Accelerator

The instructions of the AI accelerator have no operator in C, so clang gives each a builtin. [clang/lib/Headers/alm_array.h](clang/lib/Headers/alm_array.h) lists them and names the registers of the accelerator for the first argument of `__builtin_alm_array_set` and `__builtin_alm_array_get`.

```c
#include <alm_array.h>

int out[3];
const int bias[3] = {0, 0, 0};

__builtin_alm_array_set(ALM_W0, 0x04030201);    // mov r0 w0
__builtin_alm_xsh(byte);                        // xsh r0
int y = __builtin_alm_dotv(0);                  // dotv r0
__builtin_alm_dotm(bias, out);                  // dotm r0, with the sums in r0-r2
```

* `dot4`, `ssat`, `usat` and `popcnt` compute a value from their arguments and nothing else, so the optimizer may move, merge or drop them as it does an addition. `popcnt` is `__builtin_popcount`, and clang writes `popcnt` for that too.
* The others read or write the registers of the accelerator, which keep their values from one builtin to the next, so the optimizer keeps them in the order of the program. The compiler puts no value of its own in `w0`-`w2` and `x0`-`x2`.
* The register of `array_set` and `array_get` is a constant: 0 to 2 for `w0`-`w2` and 4 to 6 for `x0`-`x2`, as in the encoding of `mov`. clang refuses any other number and a variable.
* `dotm` takes the three sums from memory, loads them into `r0`-`r2`, and stores the three results through `out`.
* Each builtin is an intrinsic of LLVM, `llvm.alm.dot4` and so on, and each intrinsic one instruction, but `array_set` and `array_get`, which become `mov`. In user mode the last six need the A bit of `cr0`, as [../asc2-tests/asm/cpu_array_user.s](../asc2-tests/asm/cpu_array_user.s) says.

[test/codegen/array.ll](test/codegen/array.ll) checks the instructions that `llc` writes for the intrinsics, [test/clang/array.c](test/clang/array.c) the intrinsics that clang writes for the builtins and the registers it refuses, and [test/array.c](test/array.c) runs every builtin on the emulator at `-O0` and `-O2` with the values of the tests of the instructions in [../asc2-tests/asm/](../asc2-tests/asm/). `test/codegen.sh` runs the first and the last, `test/clang.sh` the second.

## Setjmp and Longjmp

`__builtin_setjmp` and `__builtin_longjmp` are GCC's light `setjmp` and `longjmp`: a jump from a function back into one that called it, past the frames between. The buffer is five words, and the second argument of the longjmp is always 1:

```c
void *buf[5];

if (__builtin_setjmp(buf) == 0)
    work(buf);              // which calls __builtin_longjmp(buf, 1)
else
    recover();
```

* Before the setjmp, clang stores `fp` in `buf[0]` and `sp` in `buf[2]`. The setjmp stores the address of its second return in `buf[1]` and gives 0 in `r0`. The last two words are not used.
* The longjmp loads `fp`, that address and `sp` from the buffer and jumps to the address, where the setjmp gives 1. The buffer may lie in the frame of the function that jumps, below the `sp` that it loads, where an interrupt pushes its words once `sp` has that value, so `sp` is loaded last.
* The longjmp first copies `fp` to a free register. With `-g` or `-funwind-tables`, the call frame information reaches the CFA from that copy once `fp` is loaded, and so the debugger the variables of the frame, and once `sp` is loaded it gives `lr`, `fp` and the registers that the function saved no value, since its frame lies below `sp`. With `-g` the frame base of the debug information is then a location list that leaves the jump out, so a debugger finds no argument or local of the frame at the jump. [test/codegen/cfi/longjmp.ll](test/codegen/cfi/longjmp.ll) checks these rules, and [test/cfi/longjmp.c](test/cfi/longjmp.c) checks them against a run and the frame base against the address of the jump.
* The setjmp comes back the second time with `fp` and `sp` as it left them and every other register changed, so for the allocator it changes them all. A value that lives across it is kept in the frame, and the function saves `r4`-`r7`, which the epilogues of the frames passed over would have restored for its caller. The function is marked as one that calls a function that returns twice, as `setjmp`, so LLVM gives no slot of its frame to two values and merges no registers in it.
* A function with a base register, which reaches its locals from `r7`, sets `r7` again at the second return, from `fp` as its prologue does: `(fp - N) & -A`, with N the size of the frame and A its alignment.
* As with `setjmp` in C, a local variable that is not `volatile` and changes between the setjmp and the longjmp has no defined value after the longjmp. Clang at `-O2` may give it the value that it had at the setjmp.

The printer writes the instructions of both ([AlmAsmPrinter.cpp](llvm/lib/Target/Alm/AlmAsmPrinter.cpp)), here with the buffer in `r1`:

```asm
    li  .Lresume r0         # __builtin_setjmp
    sr  r0 4(r1)
    li  0 r0
    jmp .Ldone
.Lresume:
    li  1 r0
.Ldone:

    mov fp r2               # __builtin_longjmp
    lr  0(r1) fp
    lr  4(r1) r0
    lr  8(r1) sp
    jmp r0
```

[test/codegen/sjlj.ll](test/codegen/sjlj.ll) checks the instructions that `llc` writes, [test/clang/sjlj.c](test/clang/sjlj.c) the intrinsics that clang writes for the builtins, and [test/sjlj.c](test/sjlj.c) runs the builtins on the emulator at `-O0` and `-O2`. There a longjmp from two frames below the setjmp, after they have changed `r0`-`r7`, must leave the function its values, `sp`, its locals and `r4`-`r7` of its caller: with an `alloca`, with a base register, through a copy of the buffer in the frame of the function that jumps, and a hundred times in a loop. `test/codegen.sh` runs the first and the last, `test/clang.sh` the second.

## Runtime Library

The machine multiplies 32-bit numbers and has no instruction that divides, none for 64-bit numbers and none for floating point. For these the code generator calls functions by fixed names, such as `__udivsi3` for an unsigned division, and the linker takes them from the runtime library, which the driver of clang names last on the command line of `ld.lld`.

* [lib/division.c](lib/division.c): division and the remainder of 32-bit numbers.
* [lib/llong.c](lib/llong.c): division, the remainder, multiplication and shifts of 64-bit numbers.
* [lib/memcpy.c](lib/memcpy.c), [lib/memmove.c](lib/memmove.c), [lib/memset.c](lib/memset.c) and [lib/memcmp.c](lib/memcmp.c): the functions of memory, which the code generator calls for the copy of a structure and the zeros of an array. Each is a file of its own, so a program that defines one of them, as the kernel rach2 defines `memcmp`, still links with the others.
* [lib/atomic.c](lib/atomic.c): the atomic operations `__atomic_*`. The machine has no atomic instruction, so the code generator calls these for every atomic load, store, exchange and read-modify-write of `_Atomic` objects and of the builtins `__atomic_*` and `__sync_*`, of any size. In kernel mode each turns interrupts off with `cli` around its accesses, unless they are off already. In user mode it runs them as they are, which is atomic in a process with one thread, as a process of rach2 is; a C library with threads in user mode defines its own `__atomic_*`, which the linker takes before this library. A fence emits no instruction: the machine runs the accesses of memory in the order of the program.
* The functions for `float` and `double` are those of compiler-rt, the runtime library of LLVM, compiled from the unpacked tree, among them `__mulsc3`, `__muldc3`, `__divsc3` and `__divdc3`, which multiply and divide complex numbers. The Makefile lists them.

A division by zero gives a quotient of all ones and the dividend as the remainder, as in TinyCC. A signed quotient takes the sign of C, so `-7 / 0` gives 1. The machine has no exception for it.

`make` builds the tools and then the library, `build/lib/clang/23/lib/alm/libclang_rt.builtins.a`, with the new clang.

The library is tested on the emulator:

```bash
sh test/lib.sh
```

* `lib/integer`: the files of `lib/` are plain C, so they are tested without clang. TinyCC compiles the three files and [test/lib/integer.c](test/lib/integer.c), which calls the functions by their names with numbers at the edges of their ranges. Its output must equal the output of the same file built for the computer that runs the test, where [test/lib/integer_host.c](test/lib/integer_host.c) computes each result with the operators of C.
* `lib/float`: clang compiles [test/lib/float.c](test/lib/float.c) at `-O0` and at `-O2`, and `ld.lld` links it with the library. The program adds, subtracts, multiplies, divides, compares and converts `float` and `double` values with the operators of C, among them zeros of both signs, a denormal, infinity and a NaN. Its output must equal the output of the same file built for the computer that runs the test, whose processor computes the same operations of IEEE 754. This part needs the library, so it runs after `make`.
* `lib/complex`: clang compiles [test/lib/complex.c](test/lib/complex.c) at `-O0` and at `-O2` in the same way. The program multiplies and divides `_Complex float` and `_Complex double` values with the operators of C, among them zeros of both signs, parts at the ends of the range, infinities and NaNs. Its output must equal the output of the same file built for the computer that runs the test with the same four files of compiler-rt, since C does not fix how a quotient is computed and the library of that computer gives other results for some of them. A fault in those files would change both outputs alike, so both builds must also get six products and quotients for each type whose results the program fixes, among them `(1+2i)/(1+i) = 1.5+0.5i`, a zero of each sign and the infinities and zeros that Annex G of C asks for; the program returns the number of the first that it misses.
* `lib/atomic` and `lib/atomic_irq`: clang compiles [test/lib/atomic.c](test/lib/atomic.c), whose output must equal the output of the same file built for the computer that runs the test, and [test/lib/atomic_irq.c](test/lib/atomic_irq.c), whose timer interrupts each atomic operation at each of its instructions and which must end with no check failed.

## Testing

```bash
make
sh test/encode.sh
sh test/link.sh
sh test/asm.sh
sh test/frames.sh
sh test/sched.sh
sh test/kernel/run.sh
sh test/kernel/probe.sh
```

[test/encode.sh](test/encode.sh) checks the encoder, the parser and the printer against `asa`. It makes lines of assembly from the tables of `asc.h`: every row of `INST_ENC_TABLE` with every register that each operand can name and with the smallest, the largest and a middle value of each number. `llvm-mc` and `asa` assemble the lines, and the bytes must be equal. `asa` then reads what `llvm-mc` has printed for each line and must give the same bytes again. The lines that `asa` refuses, a number one past its range among them, `llvm-mc` must refuse too.

```text
encode: 15103 lines assembled by llvm-mc and by asa, 0 differences
encode: 15115 lines printed by llvm-mc and assembled by asa, 0 differences
encode: 108 lines refused by llvm-mc and by asa, 0 differences
```

[test/link.sh](test/link.sh) checks the linker. It links the C suite of [../asc2-tests/](../asc2-tests/) with `ld.lld` from the object files of TinyCC and `asa`, runs each program on the emulator and compares its output with that of the same C built for this computer. It runs a probe whose two parts lie 200 KB apart in the boot ROM and call each other through thunks, checks that a conditional jump as far, a `jmp` as far inside a function, to a local label or to a global one that is not a function, and a far `call` to an address that is not a multiple of 4 are reported, that `-Ttext` and `-Tdata` work, that `--emit-relocs` keeps a relocation of each kind against its symbol, and that a `call` and a `jmp` to a weak function that no file defines link and go to the next instruction, from [test/link/weak.s](test/link/weak.s) and from C in [test/link/weak.c](test/link/weak.c) at `-O0` and `-O2`.

[test/asm.sh](test/asm.sh) checks the assembler against `asa`. Each program of [../asc2-tests/asm/](../asc2-tests/asm/) is assembled by `clang --target=alm -c` and by `asa -c`, and the two objects must have the same sections, symbols and relocations, field by field as `llvm-readelf` prints them, and the same bytes. The object of clang, linked by `ld.lld` with `test/link/firmware.ld`, must give the image that `asa` writes, byte for byte, and what `llvm-objdump -d` prints for it must assemble back to the same text. A word that `llvm-objdump` prints as `<unknown>` must be one that the source writes with `.long` in its text and that the CPU refuses, as `cpu_decode` of the emulator decides through [test/asm/decode.c](test/asm/decode.c). [test/asm/generic.s](test/asm/generic.s) checks the syntax of LLVM beside that of `asa`. [test/asm/regnames.s](test/asm/regnames.s), the assembly of [test/asm/regnames.c](test/asm/regnames.c) with its globals `fp`, `sp`, `lr` and `r0` in quotes, runs on the emulator and must print what the C file prints on this computer, and so must the output of `clang -S` for the C file. Last, `.balign` must pad the text with `nop` and the data with zeros, and an instruction at an offset that is not a multiple of 4 and a `jmp` 200 KB away in its section, to a local label or to a global one that is not a function, must be refused, while one as far to a function is left to a relocation.

```text
asm: 37 programs; 37 objects equal to those of asa; 37 images equal to those of asa; 37 listings of llvm-objdump assembled back to the same text, 7523 lines, 38 of them words that the CPU refuses
passed: asm/generic.s: comments of C and C++, numbers in parentheses, a macro, a weak symbol, sections with flags, .pushsection, .popsection, .balign and local labels
passed: asm/regnames.s prints what regnames.c prints on this computer:
fp = 0x00000210
sp = 0x00003200
lr = 0x00043000
r0 = 0x00040210
passed: the label r0 without quotes is refused, and "fp" in quotes is taken
passed: regnames.c through clang -S prints what regnames.c prints on this computer:
fp = 0x00000210
sp = 0x00003200
lr = 0x00043000
r0 = 0x00040210
passed: .balign pads the text with nop and the data with zeros
passed: an instruction at offset 1 is refused
passed: a jmp 200 KB away in its section is refused
passed: a jmp 200 KB away to a global label that is not a function is refused
passed: a jmp 200 KB away to a function is left to a relocation
```

[test/frames.sh](test/frames.sh) checks the code generator. The tests in [test/codegen/frames/](test/codegen/frames/) are functions in MIR, the form that a function has after instruction selection, so they need no selector: `llc` compiles each, and `FileCheck` compares the assembly with the lines of the file. Three of them also run on the emulator: `asa` assembles the assembly of `llc`, `ld.lld` links it with a harness that calls each function as C does, and the harness checks the results and the registers kept. Each is linked a second time from the object files that `llc -filetype=obj` writes, and the two images must be equal, byte for byte. One keeps 40 values live in a frame of 64 KB at `-O2`, and two jump over 132000 bytes, one of them with every register live. With the instruction selector in the tree, [test/codegen/frames/live40.c](test/codegen/frames/live40.c) does the same from C: clang compiles it at `-O0` and `-O2`, with `-S` for `asa` and with `-c`, and it runs on the emulator. [test/codegen/frames/digits.c](test/codegen/frames/digits.c), seven digits of a number, must give no vectors at `-O2`, and [test/codegen/frames/align8.c](test/codegen/frames/align8.c) runs with its local of 8-byte alignment at a multiple of 8 and 4 bytes past one.

```text
spills.mir at -O2: 39 spills and 39 reloads
passed: frames-run on the emulator, spills relax, from the object files of asa and of LLVM, one image
passed: relax-run on the emulator, relax-all, from the object files of asa and of LLVM, one image
live40.c at -O2: 38 spills and 38 reloads
passed: live40-run on the emulator, live40, from the object files of asa and of LLVM, one image
passed: align8-run on the emulator, align8, from the object files of asa and of LLVM, one image
passed: digits.c at -O2: no vectors in the IR, and clang -c compiles it
```

[test/sched.sh](test/sched.sh) times clang at `-O2` over a long basic block, [test/sched/block.c](test/sched/block.c): two runs of 2048 volatile stores around a call whose value is used after them, and with `-DLONG` a run of 8192 after the call. Each must compile within 5 s; it takes a third of a second. It is the one check here that reads the clock, since the time is what it guards. The assembly then runs on the emulator with [test/sched/main.c](test/sched/main.c), which checks the value that the call is passed, the value of the variable that the call finds, the result kept across the stores after it and the last value of the variable.

```text
passed: sched/around: clang -O2 within 5 s; twice(2048) with sink 2048 at the call and 4096 stores on the emulator
passed: sched/after: clang -O2 within 5 s; twice(0) with sink 0 at the call and 8192 stores on the emulator
```

[test/kernel/run.sh](test/kernel/run.sh) runs the cases of the Linux kernel's C that clang failed on, each reduced to the smallest C that shows the failure and named after the kernel's file it comes from. A case's `RUN:` lines compile it with clang and check the output with `FileCheck` or `-Werror`. [test/kernel/long-calls.c](test/kernel/long-calls.c) is the option `-mlong-calls`, which `arch/alm/Makefile` gives every file, and [test/kernel/size-t.c](test/kernel/size-t.c) is `size_t` and `ptrdiff_t`, which must be `unsigned int` and `int` as the kernel's `posix_types.h` makes them.

[test/kernel/probe.sh](test/kernel/probe.sh) configures the kernel of [../asc2-linux/](../asc2-linux/) for each configuration it is given, tinyconfig when none, and compiles `kernel/`, `mm/`, `fs/`, `lib/`, `init/`, `drivers/base/` and `drivers/tty/` with clang. It needs the kernel's tree that `make tree` in `../asc2-linux` unpacks, or another named by `LINUX`. The host programs of the kernel are built by gcc, since this clang makes code for Alm only. The warnings of tinyconfig come from the kernel's `fs/erofs/Kconfig`:

```text
passed: tinyconfig: 282 objects, 6 warnings, 0 errors
passed: alm_nommu_defconfig: 352 objects, 2 warnings, 0 errors
```

## What Works

The target is registered in LLVM, clang and `ld.lld`, and everything builds. The registers and the instructions are described, the assembler reads the syntax of `asa` and writes object files, the disassembler decodes, the linker links, and the code generator lays out frames, spills registers and writes assembly and object files.

* `llvm-readelf`, `llvm-objdump`, `llvm-nm`, `llvm-ar`, `llvm-objcopy` and `llvm-strip` work on the files of TinyCC and of the assembler:

    ```bash
    make -C ../asc2-tests c-suite
    build/bin/llvm-readelf -h -S -r ../asc2-tests/build/c/calls.o
    build/bin/llvm-objcopy -O binary -j .text ../asc2-tests/build/c/calls.elf calls.text
    ```

* `llvm-mc` and `clang -c` assemble the syntax of `asa` into object files, and `llvm-mc` prints each instruction with its bytes:

    ```bash
    printf 'li 0x12345678 r0\nlr 8(fp) r1\nadd r1 r0\n' | build/bin/llvm-mc -show-encoding
    ```

    ```text
    	li	22136 r0                        # encoding: [0x90,0x00,0x78,0x56]
    	lih	4660 r0                         # encoding: [0x91,0x00,0x34,0x12]
    	lr	8(fp) r1                        # encoding: [0x18,0x81,0x08,0x00]
    	add	r1 r0                           # encoding: [0x20,0x10,0x00,0x00]
    ```

* `clang` compiles C into LLVM's intermediate representation, `clang -S -emit-llvm`, at every level of optimization. It also writes assembly, `clang -S`, and object files, `clang -c`, and [test/frames.sh](test/frames.sh) runs a program of C compiled so.
* `llc` compiles a function in MIR into assembly, or into an object file with `-filetype=obj`, as [test/frames.sh](test/frames.sh) does:

    ```bash
    build/bin/llc -mtriple=alm -start-before=prolog-epilog test/codegen/frames/frame.mir -o -
    ```

    `llvm-objdump -d` disassembles.
* `ld.lld` links the object files of TinyCC and of the assembler into programs, as [Linker](#linker) above says.

## License

Everything in this directory, the patch to LLVM, clang and `ld.lld` and the files of the Alm target, is under the license of LLVM itself, the Apache License, version 2.0, with LLVM Exceptions. Its text is [LICENSE.TXT](LICENSE.TXT), a copy of `llvm/LICENSE.TXT` of the release. Each source file names the license in its first lines, as the files of LLVM do; the lists of files for CMake and `ELFRelocs/Alm.def` in the patch carry no such lines, as their neighbours in LLVM carry none. The rest of the platform is under the GNU General Public License, version 2.
