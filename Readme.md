ASC2
====

[![gds](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/gds.yaml/badge.svg)](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/gds.yaml) [![test](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/test.yaml/badge.svg)](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/test.yaml) [![docs](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/docs.yaml/badge.svg)](https://github.com/toksaitov/ttsky26e-almurut2/actions/workflows/docs.yaml)

<p align="center">
  <img src="asc2-kb/pictures/title.gif" width="512" alt="The screen of the machine writes the name of its chip: Almurut II, the heart of ASC2, with its own AI accelerator and instruction set">
</p>

ASC2, the AUCA Simple Computer, is a 32-bit teaching computer with its own instruction set, named Alm, and an AI accelerator, built from the chip to the operating system. Its system on a chip, Almurut II, is on the Tiny Tapeout shuttle TTSKY26e. Around the chip stand an emulator, an assembler, a C compiler, and the kernel Rach2 with a shell, utilities, and a showcase of programs.

It is made for courses in computer architecture and organization, operating systems, systems programming, and artificial intelligence, and its chip is the successor of the 8-bit Almurut I ([https://github.com/toksaitov/asc1-project](https://github.com/toksaitov/asc1-project)). A student can read every layer of it: the instruction that trains a neuron, the gates that run it, the assembler that encodes it, and the kernel that shares it between processes.

<p align="center">
  <a href="https://toksaitov.github.io/ttsky26e-almurut2/"><img src="asc2-kb/pictures/chip.png" alt="The layout of the Almurut II chip"></a>
  <br>
  <sub>The layout of the chip, 1.38 mm by 0.23 mm, as its build draws it.</sub>
</p>

[Demonstration Programs](#demonstration-programs) | [Getting Started](#getting-started) | [Architecture](#architecture) | [Instruction Set](#instruction-set) | [AI Accelerator](#ai-accelerator) | [Bus Protocol](#bus-protocol) | [Chip Implementation](#chip-implementation) | [Software](#software) | [Building from Source](#building-from-source) | [Hardware Setup](#hardware-setup) | [Repository Layout](#repository-layout) | [License](#license)

## Overview

| Area | Summary |
| --- | --- |
| **Instruction set** | Alm, the machine's own: 69 opcodes in one format of 4 bytes |
| **CPU** | 32 bits, 13 registers, an instruction cache of 32 words |
| **System** | Kernel and user mode, interrupts, seven exceptions, virtual memory with two levels of page tables, addresses of 32 bits (4 GB) |
| **AI accelerator** | Twelve weights and twelve inputs kept on the chip; one instruction runs a layer of a small neural network, and one more trains it |
| **Chip** | Almurut II: SKY130, 16 tiles of Tiny Tapeout, 11243 logic cells, 12.5 MHz |
| **Boards** | The Tiny Tapeout demo board, and two FPGA boards for the bench, a DE10-Lite and a Tang Nano 20K, beside an RP2040 or an RP2350 |
| **Software** | An emulator, an assembler, a C compiler, the kernel Rach2 with a shell and a file system, ten showcase programs and a game |
| **Debugging** | The CPU stops between two instructions and runs them one at a time, and three wires show every register |

## Demonstration Programs

The disk of the machine has programs that show what it can do, and each one explains itself on the screen. `tour` at the shell runs ten of them one after another, about eight minutes with nobody at the button. The pictures below are the screen of the machine, 128 by 64 pixels, recorded frame by frame from that run.

<p align="center">
  <img src="asc2-kb/pictures/race.gif" width="360" vspace="6" alt="Two bars race: the accelerator against plain code"> <img src="asc2-kb/pictures/pilot.gif" width="360" vspace="6" alt="A burkut flies between pillars, steered by a neuron">
</p>

* **`race`**: the AI accelerator against plain code on the same job. Here it learns 10 times faster and answers 1.4 times faster, with the same answers.
* **`pilot`**: a neuron in the chip starts with nothing and learns to fly the burkut from every crash. Here its flight 14 passes 19 pillars.

<p align="center">
  <img src="asc2-kb/pictures/fence.gif" width="360" vspace="6" alt="Three lines move until they separate full squares from hollow ones"> <img src="asc2-kb/pictures/scope.gif" width="360" vspace="6" alt="A noisy signal above and the filtered signal below">
</p>

* **`fence`**: three neurons, each with a line, learn to keep the sheep inside and the wolves outside.
* **`scope`**: a noisy signal comes in at the top, and twelve numbers in the chip clean it, with one instruction for every sample.

<p align="center">
  <img src="asc2-kb/pictures/guess.gif" width="360" vspace="6" alt="The chip guesses the next press of the button and keeps the score"> <img src="asc2-kb/pictures/sched.gif" width="360" vspace="6" alt="The weights of the neuron in the scheduler and its share of right guesses">
</p>

* **`guess`**: the chip learns how a person presses the button and guesses the next press. A coin is right half of the time, and the chip does better.
* **`sched`**: a neuron inside the kernel guesses whether a program will give up its turn early, and learns from every turn. Here about nine guesses of ten are right.

<p align="center">
  <img src="asc2-kb/pictures/shapes.gif" width="360" vspace="6" alt="A cube, a yurt, and a burkut turn in space as lines and with filled sides"> <img src="asc2-kb/pictures/flight.gif" width="360" vspace="6" alt="A flight over a valley drawn as a grid, under a moon">
</p>

* **`shapes`**: a cube, a yurt, and a burkut turn in space, as lines and with filled sides. For every corner the chip does the nine multiplications of the turn in one instruction.
* **`flight`**: a flight by night through a valley. The chip places 150 points of the land for every picture.

<p align="center">
  <img src="asc2-kb/pictures/film.gif" width="360" vspace="6" alt="The sun rises over mountains, a burkut flies, and night falls on a yurt"> <img src="asc2-kb/pictures/mark.gif" width="360" vspace="6" alt="The benchmark runs four kinds of work and shows a score">
</p>

* **`film`**: a day in the high mountains, a minute long, of pictures and 3D models together.
* **`mark`**: the benchmark. Four kinds of work with checked answers give one score, where 1000 points are the first machine.

The disk also has `burkut`, the game that `pilot` plays, for a person at the button: a press is a beat of the wings between pillars of rock. The sources are in [asc2-demos/](asc2-demos), and [asc2-demos/Readme.md](asc2-demos/Readme.md) tells how the programs are made and what the board measured.

## Getting Started

The whole computer runs in the emulator. Make, a C compiler, and ncurses are enough (see [Building from Source](#building-from-source)):

```bash
git clone https://github.com/toksaitov/asc2-project
cd asc2-project/asc2-rach2 && make
cd ../asc2-emulated && make
./asc -d ../asc2-rach2/build/disk.img ../asc2-rach2/build/rach2.bin
```

The kernel boots from the disk and starts its shell:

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

The emulator draws the CPU, the console, and the memory in a terminal, and `ctrl+z` pauses it to run one instruction at a time. The pictures of the showcase go to the screen of the board; `make` in [asc2-kb/pictures/](asc2-kb/pictures) records that screen from the emulator, which is how the pictures of the showcase were made.

## Architecture

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="asc2-kb/pictures/system-dark.svg">
    <img src="asc2-kb/pictures/system-light.svg" alt="The chip with its CPU, whose instruction cache is a part of it under its name, and which holds the MMU and the AI accelerator; beside the CPU, the debug port, the bus unit, the keyboard controller, the interrupt controller, and the timer; the CPU writes to the debug port and trades with the bus unit, the keyboard controller and the timer signal the interrupt controller, and it signals the CPU; the bridge gives the chip its clock and reset and joins its units by 3 debug wires and 10 bus wires both ways, 2 keyboard wires, and 1 interrupt wire; the bridge serves RAM, ROM, disk, console, keyboard, screen, button, clock, and your own devices">
  </picture>
</p>

ASC2 has two parts. The chip, Almurut II, holds the CPU with its MMU, its instruction cache, and the AI accelerator, and beside it a bus unit, a debug port, a keyboard controller, an interrupt controller, and a timer. A microcontroller beside the chip is its bridge to memory, storage, and various peripherals: it serves the RAM, the boot ROM, a console, a disk, a clock, a screen, and a button over a narrow bus of the chip's own design.

The devices of the bridge are firmware, so the same chip can use any screen, disk, or device that the bridge supports, and a new device needs no new chip. On the Tiny Tapeout demo board the bridge is the board's RP2350B. On the bench it is a Raspberry Pi Pico or an RP2350 board beside an FPGA board that holds the chip, a DE10-Lite or a Tang Nano 20K.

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

The accelerator keeps twelve weights and twelve inputs on the chip, a signed byte each, in three rows of four. A row of four cells multiplies a weight by an input in each cell and adds the products up, the step at the heart of a neural network. The cells take one row at a time: eight clocks to multiply, then the sums move to the right. The weights stay in the chip from one instruction to the next, so a small network or a filter lives there whole and does not cross the bus for every use.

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

The chip and the bridge talk over eight data wires, a byte at a time, with a strobe from each side. A request is a header byte, four address bytes, and the data of a write; the answer is a status byte and the data of a read. The bridge remembers where the last fetch was, so the fetch of the next instruction goes without an address, and a loop that fits the instruction cache fetches nothing at all.

The bus was made so that a disturbance costs a repeat, never a hang or a wrong value. The chip checks every answer, waits a fixed time for a missing one, and sends the request again; a sequence bit lets the bridge see a repeat and answer it from a copy, so every access happens once. On the bench a four-hour run was clean, and 58387 faults forced on purpose each cost one repeat and no error. Every rule on the bridge's side is firmware and can change after the chip is made. [asc2-kb/bus-protocol-v1.md](asc2-kb/bus-protocol-v1.md) has the rules.

## Chip Implementation

<p align="center">
  <a href="https://gds-explorer.tinytapeout.com/viewer?file=https://toksaitov.github.io/ttsky26e-almurut2/tinytapeout.oas&pdk=sky130A"><img src="asc2-kb/pictures/chip-glide.gif" width="480" alt="Three layers of the wires of the Almurut II chip, seen from low above them"></a>
  <br>
  <sub>Wires of the Almurut II chip. A click opens the whole layout in 3D.</sub>
</p>

The chip is in its own repository, [ttsky26e-almurut2](https://github.com/toksaitov/ttsky26e-almurut2), the project for the Tiny Tapeout shuttle TTSKY26e. Its build on GitHub makes the layout, checks it, and tests the gates. The layout opens in a browser in 3D, in the [Explorer](https://gds-explorer.tinytapeout.com/viewer?file=https://toksaitov.github.io/ttsky26e-almurut2/tinytapeout.oas&pdk=sky130A) and the [3D viewer](https://gds-viewer.tinytapeout.com/?model=https://toksaitov.github.io/ttsky26e-almurut2/tinytapeout.oas&pdk=sky130A) of Tiny Tapeout, and the [datasheet page](https://github.com/toksaitov/ttsky26e-almurut2/blob/main/docs/info.md) tells how the chip works and how to test it.

| Measure | Value |
| --- | --- |
| Process | SKY130, the open 130 nm process of SkyWater |
| Size | 16 tiles (8x2), 1378 by 226 micrometers |
| Logic | 11243 cells after synthesis, 2791 of them flip-flops |
| Layout | 53786 cells placed with the fill, 63 % of the area used, 0.92 m of wire |
| Clock | 12.5 MHz on the shuttle; the longest path takes 13.5 ns in the typical corner |
| Source | 3826 lines of SystemVerilog in 18 files |
| Checks | Design rules, layout against circuit, and antenna rules without an error; 17 of 17 checks of the Tiny Tapeout precheck |

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="asc2-kb/pictures/cells-dark.svg">
    <img src="asc2-kb/pictures/cells-light.svg" width="600" alt="A bar chart of the cells of the layout: 7200 logic gates, 2791 flip-flops, 1761 delay cells, 1366 cells of the clock tree, 1204 multiplexers, 1037 buffers, and 700 diodes">
  </picture>
</p>

The layout has 16059 cells without the fill, as its build counted them. Synthesis asked for 11243; the tools of the layout added the rest: the tree that carries the clock to every flip-flop, buffers for long wires, delay cells, and diodes that protect the gates while the chip is made.

The CPU is a state machine that finishes one instruction before the next one starts, with one adder, as the multi-cycle processor of a textbook. The four cells of the accelerator multiply one bit of a factor in a clock, and the three rows pass through them in turn, which is how twelve weights fit beside a whole CPU. [asc2-kb/cpu-design.md](asc2-kb/cpu-design.md) tells how the hardware is built and why.

## Software

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="asc2-kb/pictures/platform-dark.svg">
    <img src="asc2-kb/pictures/platform-light.svg" width="600" alt="Programs on the Rach2 kernel, on the Alm instruction set, which runs on the emulator, the simulation of the gates, the FPGA board, and the chip">
  </picture>
</p>

The same programs run on four machines: the emulator, the chip in simulation, the chip in an FPGA, and the chip of the shuttle. The emulator is the reference. Its header [asc2-emulated/asc.h](asc2-emulated/asc.h) defines the machine once, and the assembler, the tests, and the hardware all follow it.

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

**The C compiler**, [asc2-tcc/](asc2-tcc), is TinyCC with a code generator for the machine and a small runtime library. The kernel, the shell, the utilities, and the showcase are written in C and built with it.

**The kernel Rach2**, [asc2-rach2/](asc2-rach2), runs programs as processes, each with its own memory behind page tables, and the timer shares the CPU between them. It has `fork` and `execve`, a file system on the disk, system calls with the numbers of Linux, the shell `ish` with redirection, and eight utilities: `echo`, `cat`, `ls`, `cp`, `mv`, `rm`, `touch`, and the line editor `ed`.

## Building from Source

The emulator, the assembler, the compiler, the kernel, and the tests need Make (GNU Make preferred), a C compiler with C11 support, ncurses 6, and `tar` with bzip2 and `patch` for the C compiler. On Ubuntu or Debian:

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
make -C asc2-emulated     # the emulator:   asc2-emulated/asc [-p] [-k] [-d disk_file] path_to_binary
make -C asc2-assembler    # the assembler:  asc2-assembler/asa path_to_assembly output_file
make -C asc2-tcc          # the C compiler: asc2-tcc/build/tcc
make -C asc2-rach2        # the kernel and its disk: asc2-rach2/build/rach2.bin and disk.img
make -C asc2-tests        # the four suites on the emulator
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

A clone in another place is named on the command line of `make` with an absolute path, `CHIP_DIR=/path/to/ttsky26e-almurut2`; [chip.mk](chip.mk) has the rule. The suite on the simulated chip needs Verilator 5 and takes about fifteen minutes; some checks also need Icarus Verilog 13, `sv2v`, and Yosys, and the firmware of the bridge needs the Pico SDK and the Arm GCC toolchain. The Readme of each part names what it needs.

## Hardware Setup

On the demo board of Tiny Tapeout the RP2350B of the board runs the firmware of the bridge, built for the board as [asc2-bridge/Readme.md](asc2-bridge/Readme.md) tells. On the bench the same chip, without a change, is in an FPGA: in the MAX 10 of a DE10-Lite board ([asc2-targets/de10-lite/](asc2-targets/de10-lite)), built with Quartus, or in the GW2AR-18 of a Tang Nano 20K board ([asc2-targets/tang-nano-20k/](asc2-targets/tang-nano-20k)), built with the open tools of Apio. A Raspberry Pi Pico or a Waveshare RP2350-Tiny on jumper wires runs the firmware of the bridge. The board suite of [asc2-tests/](asc2-tests) passed on both FPGA boards with the clock from the bridge and with the delays of the pads of a Tiny Tapeout chip. On every board, one command loads a program and is its terminal:

```bash
python3 -I asc2-bridge/host/bridge.py run asc2-firmware/hello
```

The demo board alone runs the whole computer, with a computer on its USB port as the terminal. An OLED screen of 128 by 64 pixels and a push button add the graphics, the games, and the stepper. On the bench, `make install` in [asc2-rach2/](asc2-rach2) puts the kernel and its disk into the flash of the Pico, so the machine boots to the shell at every power-up.

## Repository Layout

This repository is the platform of the computer, everything that runs on the chip and around it:

* [asc2-emulated/](asc2-emulated): the emulator of the whole machine in C, the reference for every other implementation
* [asc2-assembler/](asc2-assembler): the assembler
* [asc2-tcc/](asc2-tcc): the C compiler, TinyCC with a code generator for the machine
* [asc2-rach2/](asc2-rach2): the kernel Rach2, its shell, and its utilities
* [asc2-demos/](asc2-demos): the showcase
* [asc2-bridge/](asc2-bridge): the firmware of the bridge for the RP2350B of the demo board and for the RP2040 or the RP2350 of the bench, the script that loads a program and is its terminal, and the memory test of the bus
* [asc2-targets/](asc2-targets): the chip on the DE10-Lite and on the Tang Nano 20K, and the checks of the chip for Tiny Tapeout with the layout run and the tests on the gates
* [asc2-tests/](asc2-tests): the tests on the emulator, on the simulated chip, and on the board
* [asc2-tools/](asc2-tools): the emulator without a screen, and the tools for firmware and disk images
* [asc2-firmware/](asc2-firmware): an example program for the bare machine
* [asc2-kb/](asc2-kb): the notes of the design, and in [asc2-kb/pictures/](asc2-kb/pictures) the pictures of this page with the scripts that make them

New to the project? Read this page first, then [asc2-emulated/Readme.md](asc2-emulated/Readme.md) for a map of the machine, [asc2-tcc/Readme.md](asc2-tcc/Readme.md) for the compiler and the calling convention, [asc2-rach2/Readme.md](asc2-rach2/Readme.md) for the kernel, and the Readme of the directory you work in. After a change, `make` in [asc2-tests/](asc2-tests) checks the machine, the compiler, and the kernel.

## License

Copyright 2026 Dmitrii Toksaitov

This project is provided for educational purposes under the GNU General Public License, version 2; its text is in [LICENSE](LICENSE). The compiler in [asc2-tcc/](asc2-tcc) keeps the license of TinyCC. The chip, in its own repository [ttsky26e-almurut2](https://github.com/toksaitov/ttsky26e-almurut2), is under the Apache License, version 2.0.
