ASC2 Emulator
=============

This directory contains the emulator of ASC2 in C: the whole computer, the Almurut II chip and its bridge, and the reference that the chip, the assembler, and the tests follow. The overview of the whole platform is in [../Readme.md](../Readme.md).

* [asc.h](asc.h) is the machine: the CPU with its instructions, interrupts, exceptions, and paging, and the devices, each written as a small C function. The hardware description must behave as this file does, and its comments are the full description of the machine.
* [asc.c](asc.c) runs the machine in a terminal.

## Building and Running

```bash
make
./asc [--console] [--ram size] [-p] [-k] [-d disk_file] program.elf|image.bin
```

* `--console` runs the serial console in the terminal. The default screen also shows the registers.
* `--ram` sets the amount of RAM, for example `--ram 8M`. The default is 192 KB. In the SDK, `asc --boot rach2`, `asc --boot xv6` and `asc --boot linux` select the memory, loader and disk together.
* `-p` starts the machine paused.
* `-k` sends the keys to the keyboard controller. Without it the keys go to the console.
* `-d` gives the machine a disk. The emulator opens the file for writing and holds an exclusive lock until exit. Guest writes change the mapped file, which the emulator flushes at exit. Use a separate copy to run another machine.

The emulator also accepts a firmware image made by the assembler in [../asc2-assembler/](../asc2-assembler/):

```bash
../asc2-assembler/asa ../asc2-firmware/hello.s ../asc2-firmware/hello
./asc ../asc2-firmware/hello
```

The screen has three panels: the CPU and the devices on the left, the console in the middle, and physical memory on the right. `ctrl+c` exits, and `ctrl+z` pauses or continues. While the machine is paused, `s` runs one instruction, `j` and `k` scroll the memory panel, and `g` and `G` jump to the start of RAM and of the boot ROM.

The emulator loads a linked firmware ELF or an assembler image. It starts with 192 KB of RAM. Use `--ram 8M` for xv6 or Linux. Sizes are whole 4 KB pages between 8 KB and 8 MB.

`asc` is an `ncurses` program and needs a terminal. Tests and scripts use `../asc2-tools/reftrace/asc_reftrace`, which runs the same [asc.h](asc.h) with no screen.

## Machine

ASC2 is a 32-bit computer in two parts. The chip, Almurut II, holds the CPU with its MMU, its instruction cache, and the AI accelerator, and beside it a bus unit, a debug port, a keyboard controller, an interrupt controller, and a timer. A microcontroller next to it, an RP2040 or an RP2350, is its bridge to memory, storage, and peripherals: it answers every memory access over a narrow bus and serves RAM, the boot ROM, a console, a disk, a clock, a screen, and a button. The emulator is both parts.

The sections below are a map. The rules themselves are in the comments of [asc.h](asc.h), and every program in [../asc2-tests/asm/](../asc2-tests/asm/) explains one part of the machine and checks it.

### Registers

* `r0`-`r7`: general-purpose registers.
* `fp`, `sp`, `lr`: the frame pointer, the stack pointer, and the link register, where `call` leaves the return address.
* `ip`: the address of the current instruction. A write to it is a jump.
* `flags`: C (carry), Z (zero), S (sign), O (overflow), I (interrupts are on), and U (user mode).
* `cr0`-`cr8`: the control registers of the kernel.
* `w0`-`w2`, `x0`-`x2`: the weights and the inputs of the AI accelerator.

Kernel mode and user mode have a stack pointer each, and `sp` names the one of the current mode. A user program cannot change I or U, and it cannot use the control registers.

### Instructions

The instruction set is called Alm. An instruction is one 32-bit word: an 8-bit opcode, two 4-bit register numbers, and a 16-bit immediate value. In assembly the source comes first and the destination last, with no commas:

```asm
    li 0x5 r0
    add r1 r0
    lr 8(fp) r2
    sr r2 -4(sp)
    cmp 0xa r0
    jl loop
```

| Instructions                                                           | Operation                                                                              |
| ---------------------------------------------------------------------- | -------------------------------------------------------------------------------------- |
| `mov`, `li`, `lih`                                                     | copy a register; load a 16-bit value with its sign; replace the upper 16 bits          |
| `lr`, `lrh`, `lrb`, `lrhu`, `lrbu`                                     | load 4, 2, or 1 bytes from a register plus a displacement; `u` loads without the sign  |
| `sr`, `srh`, `srb`                                                     | store 4, 2, or 1 bytes                                                                 |
| `push`, `pop`                                                          | the stack                                                                              |
| `add`, `adc`, `sub`, `sbb`, `cmp`                                      | arithmetic                                                                             |
| `and`, `test`, `or`, `xor`, `not`                                      | logic                                                                                  |
| `shl`, `shr`, `sar`                                                    | shifts                                                                                 |
| `mul`, `dot4`                                                          | the low 32 bits of a product; four products of signed bytes, added to a register       |
| `popcnt`, `ssat`, `usat`                                               | the count of the bits that are set; a value held in -128 to 127, or in 0 to 127        |
| `dotv`, `dotm`, `learn`, `xsh`, moves of `w0`-`w2` and `x0`-`x2`       | the AI accelerator, described below                                                    |
| `jmp`, `je`, `jne`, `jl`, `jge`, `jle`, `jg`, `jb`, `jae`, `jbe`, `ja` | jumps to a label or to the address in a register                                       |
| `sete`, `setne`, and the other eight conditions                        | 1 or 0 from a condition                                                                |
| `call`, `ret`                                                          | subroutines                                                                            |
| `int`                                                                  | a call into the kernel                                                                 |
| `hlt`, `cli`, `sti`, `iret`, `inb`, `outb`, moves of `cr0`-`cr8`       | kernel mode only                                                                       |

The source of an arithmetic, logic, or shift instruction is a register or an immediate value. A word that is not an instruction raises an exception. The table of opcodes is `INST_ENC_TABLE` in [asc.h](asc.h).

### AI Accelerator

A neuron multiplies its inputs by its weights and adds the products up. `dot4` does this for four pairs of signed bytes that it finds in two registers. The AI accelerator does it for twelve pairs that stay on the chip: three rows of four weights and four inputs. The weights of a row are the four bytes of `w0`, `w1`, or `w2`, its inputs the four bytes of `x0`, `x1`, or `x2`, and `mov` copies a word between one of these and a register of the CPU.

| Instruction | Operation                                                                                                          |
| ----------- | ------------------------------------------------------------------------------------------------------------------ |
| `dotv rd`   | adds the twelve products to `rd` and sets the flags by the sum: a neuron of twelve inputs, and its sign for a jump  |
| `dotm rd`   | adds the products of each row to a register of its own, `rd` and the two after it: three neurons, or a matrix times a vector |
| `learn ra`  | adds to every weight its input times the error of its row, a byte of `ra` in 128ths, and holds the weight in a byte  |
| `xsh ra`    | moves every input on by one place and gives the first place the low byte of `ra`: a filter, or the outputs of a layer  |

`ssat` and `usat` turn the sum of a neuron into the signed byte that the next layer takes; `usat` also turns a negative sum into zero, the rule of a rectified linear unit. `popcnt` counts the bits of a word that are set, which is the sum of 32 products in a network of one bit a weight.

A kernel saves the registers of the accelerator for a process that uses them. Bit 5 of `cr0` tells the CPU that it has: while the bit is clear, the instructions of the table and the moves of `w0`-`w2` and `x0`-`x2` raise the privileged instruction exception in user mode. The comment "Array of the Dot Products" in [asc.h](asc.h) holds the exact rules.

### Addresses

Addresses are 32 bits wide, and so are physical addresses (4 GB). A program sees them in these ranges:

* `0x80000000`-`0xffffffff` is the lower half of physical memory as the kernel sees it, with paging on or off. A user program cannot use these addresses.
* `0x00000000`-`0x7fffffff` is translated through the page tables when paging is on. With paging off, it is the lower half of physical memory.

The upper half of physical memory is reached through a page table only. Physical memory holds RAM at `0x00000000` (192 KB, or the amount that the build has set), the boot ROM at `0x00800000` (up to 256 KB), the device registers of the bridge at `0x00ff0000`, and 1 KB of RAM at `0xfffff000`, the start of the last page, for tests of addresses above 16 MB. The bridge answers every other address with a bus error. The bridge keeps both RAM and the boot ROM in its own memory, so a board with another microcontroller has another amount of RAM, and a register of the bridge holds the amount. After a reset the CPU is in kernel mode with paging off and runs the boot ROM from `0x80800000`. A 4-byte access needs an address that is a multiple of 4, and a 2-byte access an even one.

### Interrupts and Exceptions

The vector table starts at physical address 0 and holds the 4-byte address of a handler for each vector. The vectors 0-6 are the exceptions: invalid instruction, privileged instruction, misaligned address, page fault, translation miss, bus error, and `int`. A device interrupt on line `n` of the interrupt controller takes the vector 8 + `n`.

The CPU enters a handler in kernel mode with interrupts off, and it writes no memory on the way. It leaves the address to return to in `cr1`, the flags in `cr4`, the cause in `cr5`, and for a memory exception the address in `cr2`. `iret` returns. An instruction that raises an exception has changed no register, so the handler can remove the cause and return to the same instruction.

The record in `cr1`-`cr5` is the only one. While a handler has not saved it, interrupts wait, and a second exception stops the CPU for good (a double fault).

### Paging

A page is 4 KB. `cr3` holds the physical address of the top page table. The CPU reads an entry of the top table and then an entry of a second table, as a 32-bit x86 processor does, and it remembers the last 8 translations. An entry has a present bit, a write bit, a user bit, and the number of a physical page.

Two switches in `cr0` change this. Bit 0 turns paging on. Bit 1 stops the CPU from reading the tables: a translation that it does not remember then raises the translation miss exception, and the kernel hands the translation to the CPU through `cr7`. A page table lies in the first 8 MB of physical memory, where RAM is.

### Bus

Every instruction and every piece of data comes over the bus from the bridge, one request at a time. The bridge answers a request with a status: 0 if the access was done, or a number that tells why it was not. A status other than 0 raises the bus error exception, or a page fault if the request was for an entry of a page table, and the status is in the bits 26-24 of the cause.

The bridge remembers where the last instruction fetch was. While the CPU runs through consecutive instructions it asks for "the next word" and leaves the address out, which makes a fetch a third shorter. Bit 2 of `cr0` turns this off: every fetch then carries its address. A reset sets the bit, so that boot code runs on a chip whose sequential fetch does not work, and the boot code clears it. The comment at `cr0` in [asc.h](asc.h) lists what ends a run of such fetches.

Bit 4 of `cr0` turns the instruction cache on: the chip then keeps the instructions that it has fetched, 32 words in four lines of eight, and a loop that fits runs without the bus. An interrupt, an exception, `int`, `iret`, and a write to a control register empty the cache. The chip does not notice a write to memory, so a program that writes instructions and runs them passes one of these in between.

The status 5 means that the chip got no answer after four tries. The bridge may or may not have done the access by then. A register of the bridge orders such a loss for a test.

### Devices on the Chip

The devices on the chip use I/O ports, which `inb` and `outb` reach. There are three:

* The interrupt controller (ports `0x20` and `0x21`) has 8 lines, a mask, and a programmable first vector.
* The timer (ports `0x43` and `0x40`) requests an interrupt on line 0 each time it has counted down its period.
* The keyboard controller (ports `0x60` and `0x64`) holds the last byte from the keyboard, tells when a byte was lost, and requests an interrupt on line 1.

Two events can fall on the same clock of the chip, such as a new request and the delivery of an older one. The comment "Order of Events" in [asc.h](asc.h) says what the hardware does in each case.

### Devices of the Bridge

The devices of the bridge use registers in memory, from the physical address `0xff0000`: an identification register, the amount of RAM, a clock in microseconds, a console that prints and receives bytes, a disk of 4 KB sectors that the bridge copies to and from RAM by itself, a push button, and a screen of 128 by 64 pixels with a frame memory at `0xff1000` and registers that draw characters, rectangles, and pictures ([../asc2-kb/screen-and-button.md](../asc2-kb/screen-and-button.md)). They share line 2 of the interrupt controller.

### Calling Convention

The caller pushes the arguments, the last one first, and removes them after the call. The result comes back in `r0`. A function may change `r0`-`r3` and must restore `r4`-`r7`, `fp`, and `sp`. [../asc2-tcc/Readme.md](../asc2-tcc/Readme.md) has the whole convention, with the rules for 64-bit numbers and structures and the layout of the stack inside a function. A call into the kernel is `int 0x80` with the number of the call in `r0` and the arguments in `r1`-`r5`.

### Firmware Images

A firmware image is a header of three 4-byte numbers (the magic number `0x61736232`, the size of the data section, and the size of the text section) followed by the text section and the data section. The text section becomes the boot ROM, and the data section is copied into RAM at the physical address `0x1000`.
