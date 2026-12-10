ASC2
====

[![platform](https://github.com/toksaitov/asc2-project/actions/workflows/test.yaml/badge.svg)](https://github.com/toksaitov/asc2-project/actions/workflows/test.yaml) [![gds](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/gds.yaml/badge.svg)](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/gds.yaml) [![test](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/test.yaml/badge.svg)](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/test.yaml) [![docs](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/docs.yaml/badge.svg)](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/docs.yaml)

<p align="center">
  <img src="asc2-kb/pictures/title.gif" width="512" alt="The screen of the machine writes the name of its chip: Almurut II, the heart of ASC2, with its own AI accelerator and instruction set">
</p>

ASC2, the AUCA Simple Computer, is a teaching computer built from the chip to the operating system: a 32-bit computer with its own instruction set, named Alm, an AI accelerator, and its own Unix-like kernel, named Rach2. The computer is small enough to study from end to end and capable enough to run Linux. It is made for courses in computer architecture and organization, operating systems, systems programming, and artificial intelligence. Its system on a chip, Almurut II, is on the Tiny Tapeout shuttle TTSKY26e, with a layout timed for 79.8 MHz. The whole computer already runs at 37.5 MHz on an FPGA.

ASC2 runs three operating systems: Rach2, its own kernel with a file system, a shell, and utilities; xv6, the teaching system of MIT; and Linux 6.18, the mainline kernel with the MMU and paging. Linux boots into a BusyBox shell on the logic of this chip and on the Tang Nano 20K FPGA board with 8 MB of RAM, and it runs without the MMU too. This repository holds the software and tools of ASC2: an emulator, a simulation of the chip in Verilator, an assembler, three C compilers, TinyCC, Clang with an LLVM backend for Alm, and GCC, the debuggers GDB and LLDB, QEMU for the whole computer and for one program of Linux, the three operating systems with their utilities and showcase programs, the firmware of the bridge for the demo board and for the bench, versions of the chip for two FPGA boards, the DE10-Lite and the Tang Nano 20K, and the tests.

ASC2 was made at the American University of Central Asia ([https://auca.kg](https://auca.kg)), and its chip is the successor of the 8-bit Almurut I ([https://github.com/toksaitov/asc1-project](https://github.com/toksaitov/asc1-project)). A student can read every layer of it: the instruction that trains a neuron, the gates that run it, the assembler that encodes it, and the kernel that shares it between processes.

<p align="center">
  <a href="https://toksaitov.github.io/ttsky26e-almurut2/"><img src="asc2-kb/pictures/chip.png" alt="The layout of the Almurut II chip"></a>
  <br>
  <sub>The layout of the chip, 1.38 mm by 0.23 mm, as its build draws it.</sub>
</p>

[Software Development Kit](#software-development-kit) | [Demonstration Programs](#demonstration-programs) | [Getting Started](#getting-started) | [Architecture](#architecture) | [Instruction Set](#instruction-set) | [AI Accelerator](#ai-accelerator) | [Bus Protocol](#bus-protocol) | [Chip Implementation](#chip-implementation) | [Software](#software) | [Verification](#verification) | [Building from Source](#building-from-source) | [Hardware Setup](#hardware-setup) | [Repository Layout](#repository-layout) | [Acknowledgments](#acknowledgments) | [License](#license)

## Overview

| Area | Summary |
| --- | --- |
| **Instruction set** | Alm, the machine's own: 69 opcodes in one format of 4 bytes |
| **CPU** | 32 bits, 13 registers, an instruction cache of 32 words |
| **System** | Kernel and user mode, interrupts, seven exceptions, virtual memory with two levels of page tables, addresses of 32 bits (4 GB) |
| **AI accelerator** | Twelve weights and twelve inputs kept on the chip; one instruction runs a layer of a small neural network, and one more trains it |
| **Chip** | Almurut II: SKY130, 16 tiles of Tiny Tapeout, 2799 flip-flops, a layout timed for 79.8 MHz; the whole computer already runs at 37.5 MHz on an FPGA |
| **Boards** | The Tiny Tapeout demo board, and two FPGA boards for the bench, a DE10-Lite and a Tang Nano 20K, beside an RP2040 or an RP2350; the Tang Nano 20K gives the chip 8 MB of RAM in its SDRAM |
| **Software** | The kernel Rach2, xv6, and Linux 6.18.65 with the MMU and paging and without it, with BusyBox 1.38.0 on musl 1.2.6; three C compilers, TinyCC, Clang of LLVM 23.1.6 and GCC 16.2.0; int8 neural networks on the accelerator; an emulator and QEMU 11.1.4, an assembler, ten showcase programs and a game |
| **Debugging** | The CPU stops between two instructions and runs them one at a time, and three wires show every register. GDB 18.1 and LLDB 23.1.6 debug C and assembly in the emulator, in QEMU, in Rach2 through its own debug server and in Linux through kgdb, and GDB debugs Rach2 and Linux on the Tang Nano 20K board too |

## Demonstration Programs

The disk of the machine has programs that show what it can do, and each one explains itself on the screen. `tour` at the shell runs ten of them one after another, about eight minutes with nobody at the button. The pictures below are the screen of the machine, 128 by 64 pixels, recorded frame by frame from that run.

<p align="center">
  <img src="asc2-kb/pictures/race.gif" width="360" alt="Two bars race: the accelerator against plain code"> <img src="asc2-kb/pictures/pilot.gif" width="360" alt="A burkut flies between pillars, steered by a neuron">
</p>

* **`race`**: the AI accelerator against plain code on the same job. Here it learns 10 times faster and answers 1.4 times faster, with the same answers.
* **`pilot`**: a neuron in the chip starts with nothing and learns to fly the burkut from every crash. Here its flight 14 passes 19 pillars.

<p align="center">
  <img src="asc2-kb/pictures/fence.gif" width="360" alt="Three lines move until they separate full squares from hollow ones"> <img src="asc2-kb/pictures/scope.gif" width="360" alt="A noisy signal above and the filtered signal below">
</p>

* **`fence`**: three neurons, each with a line, learn to keep the sheep inside and the wolves outside.
* **`scope`**: a noisy signal comes in at the top, and twelve numbers in the chip clean it, with one instruction for every sample.

<p align="center">
  <img src="asc2-kb/pictures/guess.gif" width="360" alt="The chip guesses the next press of the button and keeps the score"> <img src="asc2-kb/pictures/sched.gif" width="360" alt="The weights of the neuron in the scheduler and its share of right guesses">
</p>

* **`guess`**: the chip learns how a person presses the button and guesses the next press. A coin is right half of the time, and the chip does better.
* **`sched`**: a neuron inside the kernel guesses whether a program will give up its turn early, and learns from every turn. Here about nine guesses of ten are right.

<p align="center">
  <img src="asc2-kb/pictures/shapes.gif" width="360" alt="A cube, a yurt, and a burkut turn in space as lines and with filled sides"> <img src="asc2-kb/pictures/flight.gif" width="360" alt="A flight over a valley drawn as a grid, under a moon">
</p>

* **`shapes`**: a cube, a yurt, and a burkut turn in space, as lines and with filled sides. For every corner the chip does the nine multiplications of the turn in one instruction.
* **`flight`**: a flight by night through a valley. The chip places 150 points of the land for every picture.

<p align="center">
  <img src="asc2-kb/pictures/film.gif" width="360" alt="The sun rises over mountains, a burkut flies, and night falls on a yurt"> <img src="asc2-kb/pictures/mark.gif" width="360" alt="The benchmark runs four kinds of work and shows a score">
</p>

* **`film`**: a day in the high mountains, a minute long, of pictures and 3D models together.
* **`mark`**: the benchmark. Four kinds of work with checked answers give one score, where 1000 points are the first machine.

The disk also has `burkut`, the game that `pilot` plays, for a person at the button: a press is a beat of the wings between pillars of rock. The sources are in [asc2-demos/](asc2-demos), and [asc2-demos/Readme.md](asc2-demos/Readme.md) tells how the programs are made and what the board measured.

## Getting Started

### Software Development Kit

The ASC2 software development kit (SDK) puts everything needed to write, build, run, and debug programs for ASC2 in one directory: the assembler `asa`, the TinyCC, Clang, and GCC compilers, GNU Make, Python, the emulators and QEMU, GDB and LLDB, the tools and files for the Tang Nano 20K and its bridge, examples, and ready-to-boot Rach2, xv6, and Linux. Nothing needs to be built or installed, and no administrator rights are needed.

| Computer | Package |
| --- | --- |
| Linux on x86-64 | `asc2-sdk-VERSION-linux-x86_64.tar.xz` |
| Linux on 64-bit Arm | `asc2-sdk-VERSION-linux-arm64.tar.xz` |
| Mac with an Intel processor | `asc2-sdk-VERSION-macos-x86_64.tar.xz` |
| Mac with Apple silicon | `asc2-sdk-VERSION-macos-arm64.tar.xz` |
| Windows 10 or 11 on x86-64 | `asc2-sdk-VERSION-windows-x86_64.zip` |
| Windows 11 on Arm | `asc2-sdk-VERSION-windows-arm64.zip` |

1. Download the package for your computer from the [latest SDK release](https://github.com/toksaitov/asc2-project/releases/latest).
2. Unpack it in any directory, your home directory included.
3. Set up the terminal: run `. ./env.sh` in the package's directory on Linux and macOS, `env.cmd` in Command Prompt or `.\env.ps1` in PowerShell on Windows. Or add the package's `bin` directory to your user `PATH` once.
4. Run `asc2-sdk-check`. Its last line is `passed`.

The [SDK guide](asc2-sdk/Guide.md) shows how to run a first program, boot an operating system, debug it, and connect a board.

### Run From Source

To boot Rach2 from a source checkout, install the tools listed under [Building from Source](#building-from-source), then run these commands.

```bash
git clone https://github.com/toksaitov/asc2-project
cd asc2-project/asc2-rach2 && make
cp -n build/disk.img rach2.img
cd ../asc2-emulated && make
./asc -d ../asc2-rach2/rach2.img ../asc2-rach2/build/rach2.bin
```

The file `rach2.img` keeps your work across builds. The kernel boots from it and starts its shell:

```text
Rach2 for Almurut II
192 KB RAM, 176 free
Welcome! This is ASC2
a 32-bit computer and
its AI accelerator.
Type tour for a show,
ls lists the programs
$ echo hello > note
$ cat note
hello
$
```

The emulator draws the CPU, the console, and the memory in a terminal, and `ctrl+z` pauses it to run one instruction at a time. It also runs the screen of the board, and `make` in [asc2-kb/pictures/](asc2-kb/pictures) turns its frames into the animations of the showcase above.

## Architecture

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="asc2-kb/pictures/system-dark.svg">
    <img src="asc2-kb/pictures/system-light.svg" alt="The chip with its CPU, whose instruction cache is a part of it under its name, and which holds the MMU and the AI accelerator; beside the CPU, the debug port, the bus unit, the keyboard controller, the interrupt controller, and the timer; the CPU writes to the debug port and trades with the bus unit, the keyboard controller and the timer signal the interrupt controller, and it signals the CPU; the bridge gives the chip its clock and reset and joins its units by 3 debug wires and 10 bus wires both ways, 2 keyboard wires, and 1 interrupt wire; the bridge serves RAM, ROM, disk, console, keyboard, screen, button, clock, and your own devices">
  </picture>
</p>

ASC2 has two parts. The chip, Almurut II, holds the CPU with its MMU, its instruction cache, and the AI accelerator, and beside it a bus unit, a debug port, a keyboard controller, an interrupt controller, and a timer. A microcontroller beside the chip is its bridge to memory, storage, and various peripherals: it serves the RAM, the boot ROM, a console, a disk, a clock, a screen, and a button over a narrow bus of the chip's own design.

The devices of the bridge are firmware, so the same chip can use any screen, disk, or device that the bridge supports, and a new device needs no new chip. On the Tiny Tapeout demo board the bridge is the board's RP2350B. On the bench it is a Raspberry Pi Pico or an RP2350 board beside an FPGA board that holds the chip, a DE10-Lite or a Tang Nano 20K. The Tang Nano 20K can give the chip 8 MB of RAM: its FPGA keeps the RAM above the bridge's 176 KB in its SDRAM and serves the chip from it, and the bridge reaches that RAM through the FPGA for the disk, the pictures of the screen, and the monitor.

The bridge also drives the clock and the reset, so it can hold the CPU between two instructions, run them one at a time, and read every register through the debug port. With a button and a small screen on the board, the bridge becomes a debugger that shows each step. A kernel that wants its registers private can lock the port until the next reset.

## Instruction Set

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="asc2-kb/pictures/instruction-dark.svg">
    <img src="asc2-kb/pictures/instruction-light.svg" width="600" alt="An instruction word: a 16-bit immediate value in bits 31 to 16, register A in bits 15 to 12, register B in bits 11 to 8, and the opcode in bits 7 to 0, with the fields of add r1 r2 and add 0x4 r2">
  </picture>
</p>

The instruction set is called Alm. Every instruction is one word of 32 bits: an opcode, two register numbers, and an immediate value of 16 bits. Bit 7 of the opcode selects the form that takes the immediate value in place of register A, so `add r1 r2` has the opcode 0x20 and `add 0x4 r2` has 0xA0. Assembly lists the source first and the destination last.

Alm is inspired by the classic x86 and ARM instruction sets, so one small machine teaches both sides of the popular ISAs. As on a 32-bit x86, a program works with flags, the devices answer at I/O ports, the ports of a PC, and the page tables have two levels. As on ARM, every instruction is one word of 32 bits, simple loads and stores, `lr` and `sr`, reach memory in place of a `mov` of many forms, `call` leaves the return address in a link register, and each mode has its own stack pointer.

| Instructions | Operation |
| --- | --- |
| `mov`, `li`, `lih` | Copy a register; load 16 bits with their sign; replace the upper 16 bits |
| `lr`, `lrh`, `lrb`, `lrhu`, `lrbu` | Load 4, 2, or 1 bytes from a register plus a displacement; `u` loads without the sign |
| `sr`, `srh`, `srb` | Store 4, 2, or 1 bytes |
| `push`, `pop` | The stack |
| `add`, `adc`, `sub`, `sbb`, `cmp` | Arithmetic |
| `and`, `test`, `or`, `xor`, `not` | Logic |
| `shl`, `shr`, `sar` | Shifts |
| `mul`, `dot4` | The low 32 bits of a product; four products of signed bytes that are added to a register |
| `popcnt`, `ssat`, `usat` | The count of the set bits; a value held in -128 to 127, or in 0 to 127 |
| `dotv`, `dotm`, `learn`, `xsh`, moves of `w0` to `w2` and `x0` to `x2` | The AI accelerator, described below |
| `jmp`, `je`, `jne`, `jl`, `jge`, `jle`, `jg`, `jb`, `jae`, `jbe`, `ja` | Jumps to a label or to the address in a register |
| `sete`, `setne`, and the other eight conditions | 1 or 0 from a condition |
| `call`, `ret` | Subroutines |
| `int` | A call into the kernel |
| `hlt`, `cli`, `sti`, `iret`, `inb`, `outb`, moves of `cr0` to `cr8` | Kernel mode only: halt, interrupts off and on, return from a handler, the I/O ports, control registers |

The registers are `r0` to `r7`, the frame pointer `fp`, the stack pointer `sp`, the link register `lr`, the instruction pointer `ip`, and `flags`. Any of them can be the source or the destination of an instruction, so a write to `ip` is a jump. The kernel has nine control registers, `cr0` to `cr8`, and a stack pointer of its own.

```asm
# Adds the numbers from 1 to 10.
main:
    li 0x0 r0
    li 0x1 r1
_next:
    add r1 r0
    add 0x1 r1
    cmp 0xa r1
    jle _next
    hlt
```

For an operating system the machine has what a course needs. Paging has pages of 4 KB and two levels of page tables; the CPU reads the tables by itself and remembers the last eight translations, or the kernel fills them in. An instruction that raises an exception has changed no register, so the kernel can remove the cause and run it again. The comments of [asc2-emulated/asc.h](asc2-emulated/asc.h) hold every rule, and [asc2-emulated/Readme.md](asc2-emulated/Readme.md) is the map of the machine.

## AI Accelerator

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="asc2-kb/pictures/accelerator-dark.svg">
    <img src="asc2-kb/pictures/accelerator-light.svg" width="600" alt="Three rows of four weights above, three rows of four inputs below, and a row of four cells between them that multiply and pass their sums to the right">
  </picture>
</p>

The accelerator is a systolic array of four cells. It keeps twelve weights and twelve inputs on the chip, a signed byte each, in three rows of four. A row of four cells multiplies a weight by an input in each cell and adds the products up, the step at the heart of a neural network. The cells take one row at a time: eight clocks to multiply, then the sums move to the right. The weights stay in the chip from one instruction to the next, so a small network or a filter lives there whole and does not cross the bus for every use.

| Instruction | What it does | What it is for |
| --- | --- | --- |
| `dotv rd` | Adds all twelve products to `rd` and sets the flags by the sum | A neuron of twelve inputs; a jump on its sign is a prediction |
| `dotm rd` | Adds the products of each row to a register of its own | A layer of three neurons at once; a matrix times a vector |
| `learn ra` | Moves every weight by its input times an error, a byte of `ra` for a row | A step of training in place |
| `xsh ra` | Moves the inputs on by one cell and takes a new byte | A filter over a stream; a history of events |
| `dot4 ra rb rd` | Multiplies the four bytes of `ra` by those of `rb` and adds the products to `rd` | A neuron whose weights live in ordinary registers |
| `ssat rd`, `usat rd` | Holds `rd` within a signed byte, or within 0 to 127 | The output of one layer as the input of the next; `usat` is the rectified linear unit |
| `popcnt ra rd` | Counts the bits of `ra` that are set | Networks with weights of one bit: 32 inputs in one instruction |

A neuron with its training is ten instructions. This is the whole neuron of `pilot`, from [asc2-demos/pilot_asm.s](asc2-demos/pilot_asm.s):

```asm
# int pilot_guess(unsigned int inputs)
pilot_guess:
    lr 0(sp) r0
    mov r0 x0
    li 0x0 r0
    dotv r0
    ret

# void pilot_learn(unsigned int inputs, unsigned int error)
pilot_learn:
    lr 0(sp) r0
    mov r0 x0
    lr 4(sp) r0
    learn r0
    ret
```

The board measured five small jobs, each written for the plain chip, for the chip with its instruction cache, and for the cache with the accelerator. Each bar is measured on the FPGA board against the same job as plain code on the same chip with the cache off. The accelerator pays most where the work stays in the chip: a step of learning runs 38.8 times faster, in 65 microseconds in place of 2535 at a clock of 12.5 MHz.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="asc2-kb/pictures/gain-dark.svg">
    <img src="asc2-kb/pictures/gain-light.svg" alt="A bar chart of five jobs, measured on the FPGA board against the same job as plain code with the cache off, 1 time. With the cache, and with the cache and the AI accelerator: a step of learning 3.4 and 38.8 times faster, a neuron of 256 one-bit inputs 7.2 and 10.0, a small network 2.0 and 9.9, a filter 6.2 and 9.3, a neuron of a layer 4.5 and 4.6">
  </picture>
</p>

The kernel uses the accelerator itself: a small network in its scheduler guesses whether a process will sleep before its turn ends. Every process has its own set of weights and inputs, which the kernel swaps only when another process asks for them, as kernels of the PC do with the registers of the floating-point unit. [asc2-kb/array-design.md](asc2-kb/array-design.md) has the design, the measurements, and the sizes of the variants that were laid out.

## Bus Protocol

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="asc2-kb/pictures/bus-dark.svg">
    <img src="asc2-kb/pictures/bus-light.svg" width="600" alt="A read of a word: the chip sends a header and four address bytes, the bridge answers with a status byte and four data bytes. A fetch of the next instruction: the chip sends the header alone">
  </picture>
</p>

The chip and the bridge talk over eight data wires, a byte at a time: the chip changes `REQ` for each byte, and the bridge answers each change by bringing `ACK` to the level of `REQ`. A request is a header byte, four address bytes, and the data of a write; the answer is a status byte and the data of a read. The bridge remembers where the last fetch was, so the fetch of the next instruction goes without an address, and a loop that fits the instruction cache fetches nothing at all.

The bus was made so that a disturbance costs a repeat, never a hang or a wrong value. The chip checks every answer, waits a fixed time for a missing one, and sends the request again; a sequence bit lets the bridge see a repeat and answer it from a copy, so every access happens once. After four failed tries in a row the request ends with a link error, and the kernel gets a bus error exception. On the bench a four-hour run was clean, and 58387 faults forced on purpose each cost one repeat and no error. Every rule on the bridge's side is firmware and can change after the chip is made. [asc2-kb/bus-protocol-v1.md](asc2-kb/bus-protocol-v1.md) has the rules.

The second revision of the chip adds two pins. If three repeats of a request find the bridge deaf even to their first byte, the chip lets the bus go, raises `BUS_OFF`, and waits for the bridge to reset it. `SAFE_N` chooses at the reset a safe start, in which the instruction cache stays empty and every fetch carries its address, so a chip with a fault in either part still runs every program.

## Chip Implementation

<p align="center">
  <a href="https://gds-explorer.tinytapeout.com/viewer?file=https://toksaitov.github.io/ttsky26e-almurut2/tinytapeout.oas&pdk=sky130A"><img src="asc2-kb/pictures/chip-glide.gif" width="480" alt="Three layers of the wires of the Almurut II chip, seen from low above them"></a>
  <br>
  <sub>Wires of the Almurut II chip. A click opens the whole layout in 3D.</sub>
</p>

The chip is in its own repository, [https://github.com/toksaitov/ttsky26e-almurut2](https://github.com/toksaitov/ttsky26e-almurut2), the project for the Tiny Tapeout shuttle TTSKY26e. Its build on GitHub makes the layout, checks it, and tests the gates. The layout opens in a browser in 3D, in the Explorer of Tiny Tapeout, [https://gds-explorer.tinytapeout.com/viewer?file=https://toksaitov.github.io/ttsky26e-almurut2/tinytapeout.oas&pdk=sky130A](https://gds-explorer.tinytapeout.com/viewer?file=https://toksaitov.github.io/ttsky26e-almurut2/tinytapeout.oas&pdk=sky130A), and in its 3D viewer, [https://gds-viewer.tinytapeout.com/?model=https://toksaitov.github.io/ttsky26e-almurut2/tinytapeout.oas&pdk=sky130A](https://gds-viewer.tinytapeout.com/?model=https://toksaitov.github.io/ttsky26e-almurut2/tinytapeout.oas&pdk=sky130A), and the datasheet page, [ttsky26e-almurut2/docs/info.md](https://github.com/toksaitov/ttsky26e-almurut2/blob/main/docs/info.md), tells how the chip works and how to test it.

| Measure | Value |
| --- | --- |
| Process | SKY130, the open 130 nm process of SkyWater |
| Size | 16 tiles (8x2), 1378 by 226 micrometers |
| Logic | 17084 working cells, 2799 of them flip-flops |
| Layout | 52872 cells placed with the fill, 54.8 % of the area used, 0.92 m of wire |
| Speed | The layout is timed for 79.8 MHz, the speed its longest path allows at typical conditions. The whole computer runs at 37.5 MHz on an FPGA, where the board suite passed. [asc2-targets/tiny-tapeout/Readme.md](asc2-targets/tiny-tapeout/Readme.md#layout) gives the timing in each corner of the process |
| Power | 6.0 mW at typical conditions, as the tools of the layout estimate it |
| Source | 3995 lines of SystemVerilog in 18 files |
| Checks | Design rules, layout against circuit, and antenna rules without an error; 18 of 18 checks of the Tiny Tapeout precheck; the gates proven equal to the source |

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="asc2-kb/pictures/cells-dark.svg">
    <img src="asc2-kb/pictures/cells-light.svg" width="600" alt="A bar chart of the working cells of the layout: 8518 logic gates, 4651 buffers, 2799 flip-flops, 650 diodes, and 466 cells of the clock tree">
  </picture>
</p>

The layout has 17084 working cells, and 4399 tap cells and 31389 fillers complete the rows. Besides the gates and the flip-flops of the design, the tools of the layout added buffers that keep the timing, the tree that carries the clock to every flip-flop, and diodes that protect the gates while the chip is made.

The CPU is a state machine that finishes one instruction before the next one starts, with one adder, as the multi-cycle processor of a textbook. The four cells of the accelerator multiply one bit of a factor in a clock, and the three rows pass through them in turn, which is how twelve weights fit beside a whole CPU. [asc2-kb/cpu-design.md](asc2-kb/cpu-design.md) tells how the hardware is built and why.

## Software

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="asc2-kb/pictures/platform-dark.svg">
    <img src="asc2-kb/pictures/platform-light.svg" width="600" alt="Programs on three kernels, Rach2, xv6, and Linux 6.18 with the MMU, built by three C compilers, TinyCC, Clang of LLVM and GCC, on the Alm instruction set, which runs on the emulator, QEMU, the simulation of the gates, two FPGA boards, and the chip">
  </picture>
</p>

The same programs run on five machines: the emulator, QEMU, the chip in simulation, the chip in an FPGA, and the chip of the shuttle; in lockstep QEMU gives the emulator's run to the instruction. The emulator is the reference. Its header [asc2-emulated/asc.h](asc2-emulated/asc.h) defines the machine once, and the assembler, the tests, and the hardware all follow it.

**The emulator**, [asc2-emulated/](asc2-emulated), is the whole machine in C, the chip and the bridge together. It shows the registers, the translations, the devices, the console, and the memory, and runs one instruction at a time on request.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="asc2-kb/pictures/emulator-dark.svg">
    <img src="asc2-kb/pictures/emulator-light.svg" width="600" alt="The emulator: the registers of the CPU on the left, and the console with the shell and the start of the output of ls on the right">
  </picture>
  <br>
  <sub>The top left part of the emulator's screen: the registers, and the console after <code>ls</code> at the shell.</sub>
</p>

**The assembler**, [asc2-assembler/](asc2-assembler), writes firmware images for the boot ROM and ELF32 object files for the linker. It takes the encodings from the header of the emulator, so the two cannot disagree about an instruction.

**Three C compilers** build the software. [asc2-tcc/](asc2-tcc) is TinyCC with a code generator for the machine and a small runtime library; it builds Rach2, its shell and utilities, the showcase, and xv6. [asc2-llvm/](asc2-llvm) is LLVM 23.1.6 with a target for Alm: clang compiles C at `-O2`, `ld.lld` links, and `llvm-mc`, `llvm-objdump` and the other tools read and write the object files of the assembler. Clang builds Linux, musl and the neural networks, and builds Rach2 and its programs smaller and faster than TinyCC does. [asc2-gcc/](asc2-gcc) is GCC 16.2.0 with a target for Alm, `alm-elf-gcc`, whose objects call those of clang and link with them. GCC builds Rach2, xv6 and Linux, and passes 1781 of the 1820 programs of its own torture suite at `-O2` and fails none; the other 39 need a hosted C library, the math library, trampolines for nested functions, 128-bit integers, decimal floating point or an x86 computer. [asc2-musl/](asc2-musl) is musl 1.2.6, the C library of the programs under Linux.

**The debuggers**, GDB 18.1 of [asc2-gdb/](asc2-gdb) and LLDB 23.1.6 of [asc2-llvm/](asc2-llvm), connect to the debug server of the emulator, to QEMU, to Rach2 through its own debug server on the console and to Linux through kgdb, and GDB also to Rach2 and to Linux on the Tang Nano 20K board. They stop at breakpoints, step through C and assembly, and show the registers of the CPU, of the system and of the AI accelerator, and GDB follows a backtrace from a handler of Rach2 or Linux into the code that the trap interrupted.

**QEMU**, [asc2-qemu/](asc2-qemu), is QEMU 11.1.4 with a target for Alm. `qemu-system-alm -M asc2` is the whole computer, which boots Rach2, xv6 and Linux, and on a Linux host `qemu-alm` runs one program of Linux, BusyBox among them. QEMU translates Alm into the instructions of the host and runs xv6's `usertests` 9 times and a neural network 27 times as fast as the emulator, and in its lockstep mode a run is the emulator's to the instruction.

**The kernel Rach2**, [asc2-rach2/](asc2-rach2), runs programs as processes, each with its own memory behind page tables, and the timer shares the CPU between them. It has `fork` and `execve`, a file system on the disk, system calls with the numbers of Linux, the shell `ish` with redirection, and eight utilities: `echo`, `cat`, `ls`, `cp`, `mv`, `rm`, `touch`, and the line editor `ed`.

**Linux**, [asc2-linux/](asc2-linux), is Linux 6.18.65 ported to Alm and built by clang, as two kernels. The kernel with the MMU gives each process its own page tables, shares the pages of a `fork` until one side writes, and runs BusyBox 1.38.0 linked with musl 1.2.6: the shell `ash`, the tools on files and text, `init`, `mount`, `ps`, `free`, `dmesg` and `vi`. The kernel without the MMU runs programs in the flat format under a small shell of its own. Both have drivers for the interrupt controller, the timer, the console and the disk, and both boot to their shells on the chip in Verilator behind 8 MB of RAM and on the Tang Nano 20K with 8 MB of RAM. [asc2-linux/Readme.md](asc2-linux/Readme.md) describes the port, and `make linux-suite` and `make linux-mmu-suite` in [asc2-tests/](asc2-tests/Readme.md) boot the two kernels in the emulator and check a session of each.

**xv6**, [asc2-xv6/](asc2-xv6), is the teaching system that MIT wrote after Unix Version 6, ported from the x86 to this machine and built with TinyCC and the assembler. It boots from its own disk to its shell on a machine with 8 MB of RAM, with `ls`, `cat`, `grep`, `wc`, pipes, and its test program `usertests`, whose 35 tests pass in about 6.6 billion instructions in the emulator.

**The neural networks**, [asc2-nn/](asc2-nn), are a library of int8 inference in C: dense layers, convolutions, ReLU, max pooling and argmax, each written in plain C and on the array of the accelerator, and the two forms give the same bytes. Two recognizers of synthetic digits run on it: three dense layers read 99.75 % of 2000 held-out pictures, and a convolution with a dense layer 99.60 %. On the simulated chip, with memory that answers at once, the array form runs a dense layer of 256 inputs and 64 outputs in 3.5 times fewer instructions and 2.2 times fewer clocks than plain C, a convolution of a picture to eight channels by windows of 3 x 3 in 2.9 times fewer clocks, and the whole dense recognizer in 1.9 times fewer. [asc2-nn/Readme.md](asc2-nn/Readme.md) gives every count.

## Verification

Every layer is checked against the one below it, down to the gates of the layout, and the checks themselves are checked: mistakes are planted one at a time to see a test fail.

| Proof | Result |
| --- | --- |
| **The emulator** | 56 checks pass: 37 assembly programs, 4 long runs of the accelerator against a model in Python, 8 C programs, and 7 sessions of the kernel |
| **Linux** | Both kernels boot to their shells in the emulator and on the simulated chip behind 8 MB, where a session typed at the shell equals the expected one, and on the Tang Nano 20K with 8 MB of RAM; the session with the MMU runs BusyBox and a program of musl that checks `fork`, `brk`, the growth of the stack and `SIGSEGV`, writes a file to the disk and reads it back after a reboot |
| **xv6** | Five sessions on the emulator: the boot to the shell, a boot from a disk with a damaged log that must stop at a panic, the shell and its programs, a second boot from the disk that the first has written, and the 35 tests of `usertests`; on the simulated chip, the boot and a session of `ls`, a pipe and `cat` |
| **Clang** | The C programs and the sessions of the kernel Rach2 pass, built by clang at `-O2` and linked by `ld.lld`; `llvm-mc` and `asa` assemble 15103 lines of every encoding to the same bytes |
| **GCC** | The C programs and the sessions of Rach2 pass, built by GCC at `-O2`, and so do xv6 with `usertests` and both kernels of Linux; 1057 random programs of csmith, each built at `-O0` and at `-O2`, print what they print on the host; 1781 of the 1820 torture programs of GCC pass at `-O2` and none fails, and the other 39 need a hosted C library, the math library, trampolines for nested functions, 128-bit integers, decimal floating point or an x86 computer |
| **The debuggers** | GDB and LLDB give the same session of `break`, `bt`, `print`, `step`, `finish` and `x/4i` on every debug server, on programs of clang and GCC; on Rach2 of clang and of GCC, in the emulator and in QEMU, they also stop in the shell and in the kernel, write memory and break in at the shell's prompt; and GDB finds the frame at every instruction of a function built at `-O2` |
| **QEMU** | In lockstep the assembly programs give the emulator's trace instruction by instruction, and the sessions of Rach2, xv6 and Linux and the neural networks pass the checks of their suites; in user mode the programs of musl and BusyBox print their expected lines |
| **The neural networks** | Every layer, in plain C and on the array, gives the bytes of plain C on the host, and both recognizers name the digits of 20 test pictures in both forms on the emulator |
| **The chip against the emulator** | The same programs and the kernel run on the simulated chip, and every instruction and every request on the bus equals the emulator's |
| **Random programs** | 3000 programs, 17.2 million instructions, all opcodes, 73 kinds of traps, and 48 combinations of modes: the chip and the emulator never differ |
| **The gates** | The gates of the layout are proven equal to the source, and the cocotb test passes on them with the delays of the layout in the slow, typical, and fast corners |
| **The bus** | Four hours on the bench without an error, and 58387 faults forced on purpose: each cost one repeat and no wrong value |
| **RAM in the FPGA** | On the Tang Nano 20K with the bridge paired, the kernel's sessions, its showcase and tour and the timing of blits and disk reads (`make board-tang-8m`, 11 checks) and three sessions of Linux with and without the MMU (`make board-tang-8m-linux`) pass at 37.5 MHz and at 50 MHz with no request broken off or repeated; in simulation the kernel runs on the chip with this way into RAM, step by step against the emulator (`make machine`) |
| **Planted mistakes** | 105 in the hardware of the accelerator and 25 in its rules: the tests caught every one that changes a result |
| **The boards** | All 49 checks of the board suite pass on two FPGA boards; the whole computer runs at 37.5 MHz on the Tang Nano 20K, and every board session passes at 50 MHz |
| **The timing** | The layout is timed for 79.8 MHz, and its timing holds at 37.5 MHz, the speed of the whole computer, in every corner of the process |

On the bench, `make board-suite` runs the programs and the sessions of the kernel on the chip in the FPGA and compares what they print, and the frame on the display, with the emulator. [asc2-tests/Readme.md](asc2-tests/Readme.md) describes the suites and tells how to add a program, and [asc2-tests/Coverage.md](asc2-tests/Coverage.md) lists what each program checks. On every push, [.github/workflows/test.yaml](.github/workflows/test.yaml) runs the emulator, bridge and short chip checks. A tag or a manual run also runs the full chip suite.

## Building from Source

The emulator, the assembler, TinyCC, the kernel, and the tests need Make (GNU Make preferred), a C compiler with C11 support, ncurses 6, and `tar` with bzip2 and `patch` for TinyCC. On Ubuntu or Debian:

```bash
sudo apt-get update
sudo apt-get install -y make gcc libncurses-dev bzip2 patch
```

On macOS with Homebrew:

```bash
brew install make gcc ncurses
```

Each part builds with `make` in its directory, from the root of the platform:

```bash
make -C asc2-emulated              # the emulator: asc2-emulated/asc [-p] [-k] [-d disk_file] path_to_binary
make -C asc2-assembler             # the assembler: asc2-assembler/asa path_to_assembly output_file
make -C asc2-tcc                   # TinyCC: asc2-tcc/build/tcc
make -C asc2-rach2                 # the kernel and its disk: asc2-rach2/build/rach2.bin and system.img
make -C asc2-xv6                   # xv6 and its disk: asc2-xv6/build/xv6.bin and fs.img
make -C asc2-tests                 # the four suites on the emulator
make -C asc2-tests clang-suite     # the C and kernel suites built by clang, after make -C asc2-llvm
make -C asc2-llvm                  # clang and ld.lld for Alm: asc2-llvm/build/bin
make -C asc2-musl                  # the C library of Linux: asc2-musl/build/sysroot
make -C asc2-tests linux-suite     # Linux without the MMU, after make -C asc2-llvm
make -C asc2-tests linux-mmu-suite # Linux with the MMU and BusyBox, after make -C asc2-llvm
make -C asc2-gcc                   # GCC for Alm: asc2-gcc/build/install/bin/alm-elf-gcc, after make -C asc2-llvm
make -C asc2-gdb                   # GDB for Alm: asc2-gdb/build/bin/alm-elf-gdb
make -C asc2-llvm lldb             # LLDB for Alm: asc2-llvm/build-lldb/bin/lldb
make -C asc2-qemu                  # QEMU for Alm: asc2-qemu/build/obj/qemu-system-alm, and qemu-alm on Linux
```

A first program in assembly, [asc2-firmware/hello.s](asc2-firmware/hello.s), prints a greeting and then prints back what is typed:

```bash
./asc2-assembler/asa ./asc2-firmware/hello.s ./asc2-firmware/hello
./asc2-emulated/asc ./asc2-firmware/hello
```

The builds that need the hardware description of the chip read it from a clone of the chip's repository beside this one. These are the FPGA build, the checks for Tiny Tapeout, the suite on the simulated chip, and the pin check of the bridge:

```bash
git clone https://github.com/toksaitov/asc2-project
git clone https://github.com/toksaitov/ttsky26e-almurut2
cd asc2-project/asc2-tests/chip && make
```

A clone in another place is named on the command line of `make` with an absolute path, `CHIP_DIR=/path/to/ttsky26e-almurut2`; [chip.mk](chip.mk) has the rule. The suite on the simulated chip needs Verilator 5.032 or later and takes about fifty minutes on an AMD Ryzen 9 7950X3D, on which `make` runs it on one thread, and more than an hour on one of GitHub's runners, so the workflow shares it among five jobs; some checks also need Icarus Verilog 13, `sv2v`, and Yosys, and the firmware of the bridge needs the Pico SDK and the Arm GCC toolchain. The Readme of each part names what it needs.

## Hardware Setup

On the demo board of Tiny Tapeout the RP2350B of the board runs the firmware of the bridge, built for the board as [asc2-bridge/Readme.md](asc2-bridge/Readme.md) tells. On the bench the same chip, without a change, is in an FPGA: in the MAX 10 of a DE10-Lite board ([asc2-targets/de10-lite/](asc2-targets/de10-lite)), built with Quartus, or in the GW2AR-18 of a Tang Nano 20K board ([asc2-targets/tang-nano-20k/](asc2-targets/tang-nano-20k)), built with the open tools of Apio. A Raspberry Pi Pico or a Waveshare RP2350-Tiny on jumper wires runs the firmware of the bridge. The board suite of [asc2-tests/](asc2-tests) passed on both FPGA boards with the clock from the bridge and with the delays of the pads of a Tiny Tapeout chip, on the Tang Nano 20K at 12.5, 25, 30, and 37.5 MHz. On every board, one command loads a program and is its terminal:

```bash
python3 -I asc2-bridge/host/bridge.py run asc2-firmware/hello
```

The demo board alone runs the whole computer, with a computer on its USB port as the terminal. An OLED screen of 128 by 64 pixels and a push button add the graphics, the games, and the stepper. On the bench, `make install` in [asc2-rach2/](asc2-rach2) puts the kernel and its disk into the flash of the Pico, so the machine boots to the shell at every power-up.

## Repository Layout

This repository is the platform of the computer, everything that runs on the chip and around it:

* [asc2-emulated/](asc2-emulated): the emulator of the whole machine in C, the reference for every other implementation
* [asc2-assembler/](asc2-assembler): the assembler
* [asc2-tcc/](asc2-tcc): TinyCC with a code generator for the machine, the first of the three C compilers
* [asc2-rach2/](asc2-rach2): the kernel Rach2, its shell, and its utilities
* [asc2-linux/](asc2-linux): the port of Linux, its loader, its drivers, and its root file systems
* [asc2-llvm/](asc2-llvm): the Alm target of LLVM, clang, `ld.lld`, and `lldb`
* [asc2-gcc/](asc2-gcc): the Alm target of GCC
* [asc2-gdb/](asc2-gdb): the Alm port of GDB
* [asc2-qemu/](asc2-qemu): the Alm port of QEMU, the whole computer and the user mode for programs of Linux
* [asc2-musl/](asc2-musl): the port of musl, the C library of the programs under Linux
* [asc2-xv6/](asc2-xv6): xv6, the teaching system of MIT, ported to the machine
* [asc2-nn/](asc2-nn): the int8 neural networks in plain C and on the array of the accelerator, and two recognizers of digits
* [asc2-demos/](asc2-demos): the showcase
* [asc2-bridge/](asc2-bridge): the firmware of the bridge for the RP2350B of the demo board and for the RP2040 or the RP2350 of the bench, the script that loads a program and is its terminal, and the memory test of the bus
* [asc2-targets/](asc2-targets): the chip on the DE10-Lite and on the Tang Nano 20K, and the checks of the chip for Tiny Tapeout with the layout run and the tests on the gates
* [asc2-tests/](asc2-tests): the tests on the emulator, on the simulated chip, and on the board
* [asc2-sdk/](asc2-sdk): the recipes and checks for the SDK packages
* [asc2-tools/](asc2-tools): the emulator without a screen, and the tools for firmware and disk images
* [asc2-firmware/](asc2-firmware): an example program for the bare machine
* [asc2-kb/](asc2-kb): the notes of the design, and in [asc2-kb/pictures/](asc2-kb/pictures) the pictures of this page with the scripts that make them

New to the project? Read this page first, then [asc2-emulated/Readme.md](asc2-emulated/Readme.md) for a map of the machine, [asc2-tcc/Readme.md](asc2-tcc/Readme.md) for TinyCC and the calling convention, [asc2-rach2/Readme.md](asc2-rach2/Readme.md) for the kernel, and the Readme of the directory you work in. After a change, `make` in [asc2-tests/](asc2-tests) checks the machine, TinyCC, and the kernel.

## Acknowledgments

Thanks to students, faculty, and management of the Software Engineering Department, the administration of the American University of Central Asia, and the whole AUCA community for support, ideas, and recommendations. The chip is made through Tiny Tapeout ([https://tinytapeout.com](https://tinytapeout.com)), which brings the open SKY130 process and its tools within the reach of a course.

<p align="center">
  <a href="https://auca.kg"><img src="asc2-kb/pictures/support.png" alt="Supported by the Presidential Research and Education Fund (PREF) of the American University of Central Asia"></a>
</p>

## License

Copyright 2026 Dmitrii Toksaitov

This project is provided for educational purposes under the GNU General Public License, version 2; its text is in [LICENSE](LICENSE). The compiler in [asc2-tcc/](asc2-tcc) keeps the license of TinyCC. The Alm target of LLVM in [asc2-llvm/](asc2-llvm) is under the license of LLVM, the Apache License, version 2.0, with LLVM Exceptions. The Alm target of GCC in [asc2-gcc/](asc2-gcc) and the port of GDB in [asc2-gdb/](asc2-gdb) are under the GNU General Public License, version 3 or later, as GCC and GDB are, with the GCC Runtime Library Exception on the files of libgcc. The port of QEMU in [asc2-qemu/](asc2-qemu) is under the GNU General Public License, version 2 or later, as QEMU is. The port of xv6 in [asc2-xv6/](asc2-xv6) and the files of musl in [asc2-musl/](asc2-musl) keep the MIT license of xv6 and of musl. The port of Linux in [asc2-linux/](asc2-linux) is under the kernel's license, the GNU General Public License, version 2, with the Linux syscall note on the headers that programs include. BusyBox, which the build of the root file system in [asc2-linux/rootfs/](asc2-linux/rootfs) fetches from busybox.net, is under the GNU General Public License, version 2 only. [asc2-bridge/firmware/pico_sdk_import.cmake](asc2-bridge/firmware/pico_sdk_import.cmake), a copy of the file of the Pico SDK, keeps its BSD-3-Clause license and its notice. The chip, in its own repository [https://github.com/toksaitov/ttsky26e-almurut2](https://github.com/toksaitov/ttsky26e-almurut2), is under the Apache License, version 2.0.
