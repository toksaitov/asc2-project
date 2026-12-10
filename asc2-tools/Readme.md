ASC2 Tools
==========

This directory contains tools that the tests and the builds of ASC2 run on the computer that builds the software: an emulator without a screen, a converter from a linked program to a firmware image, and a tool for the disk images of the kernel. The overview of the whole platform is in [../Readme.md](../Readme.md).

* [reftrace/](reftrace/): `asc_reftrace`, the emulator without a screen. It runs an ELF file or a firmware image until the CPU is parked, prints one line of CPU state for every instruction that has run, and reports the result that the program has left in `r0`. Use `--ram 8M` for 8 MB of RAM or `--board tang-20k-8m` for the Tang with 8 MB and a disk that reaches the first 192 KB. [trace_common.h](reftrace/trace_common.h) holds the format of the lines, the exit statuses, and the code that the runner shares with `asc_trace` in [asc2-tests/chip/](../asc2-tests/chip/), which runs an image on the hardware description of the chip.
* [elf2fw/](elf2fw/): `asc_elf2fw`, which turns a program linked by TinyCC or by `ld.lld` of LLVM into a firmware image. Use `--ram 8M` for an 8 MB machine.
* [krffs/](krffs/): `asc_krffs`, which makes a disk image with the file system of the kernel from files of this computer, adds files to such an image, and lists, reads, and checks it.
* [gdbstub/](gdbstub/): the target description of Alm for GDB's remote protocol, [target.xml](gdbstub/target.xml) and its three features, and `copy-xml.sh`, which copies them into GDB's, QEMU's and Linux's trees and checks the copies. [debug-interface.md](gdbstub/debug-interface.md) is the contract of every debug server of Alm.

## Running a Program Without a Screen

```bash
make -C reftrace
reftrace/asc_reftrace [--ram size | --board tang-20k-8m] [-n max_retired] [-q] [-r] [-c] [-j start,return] [-u until_text] [-e event_file] [-i console_input_file] [-p prompt_text] [-o console_output_file] [-d disk_file] [-s disk_output_file] [-b bus_log_file] [-f screen_file] [-m film_file] [-l last_file] [-y map_file] path_to_binary
```

* `-n` sets the number of instructions after which the tool gives up (100000 without it).
* `-q` prints no lines of CPU state.
* `-r` fills the RAM around the variables of the program with the byte `0xff` before the start. The RAM of the real machine is not zero after a reset, and a program that counts on zeros there fails with this option.
* `-c` prints the number of instructions that have run as the last line, `retired` and the number, however the run has ended.
* `-j` counts one call: from the first fetch of the instruction at `start` to the instruction that returns to `return`, which is the call's `ret`. It prints `window`, the instructions that have retired in the call and the requests that the CPU has sent on the bus in it, after the count of `-c`. The two addresses are in C's notation, such as `0x80800018,0x8080000c`. Only the first call counts, and a call that has not returned at the end of the run prints nothing.
* `-u` ends the run with success after the step of the byte that completes the given text on the console, and prints the count as `-c` does. The devices take that step too, so the screen of `-f` is the screen after the byte. It shows the byte only while the screen is the console's: once a program has drawn, the emulator draws no byte of the console until a kernel gives the screen back. It is for a program that never parks the CPU, such as a kernel at the prompt of its shell. Reaching the limit of `-n` before the text ends with the status 4, and so does a program that parks the CPU with the pass code before it. A program that parks the CPU with a failure code before the text ends with the status 1, as without `-u`.
* `-e` names a file with the bytes that the keyboard sends.
* `-i` names a file with the bytes that the console receives.
* `-p` holds the bytes of `-i` back and lets a line of them through, with its new line, each time the console has printed the given text. It is for a program that prompts for every line, such as a shell: each line is typed after its prompt, as a person types it. The text must be printed nowhere but in a prompt.
* `-o` names a file for what the program prints on the console.
* `-d` names a file with the contents of the disk. The file is not changed.
* `-s` names a file for the contents of the disk at the end of the run.
* `-b` names a file for the requests that the CPU sends on the bus, one per line: a fetch with its address, a fetch of "the next word", a read, or a write, with the mode, the size, the address, the value, and the answer.
* `-f` names a file for what the screen shows at the end of the run: a line with the number of frames that have reached it, then a character for every pixel.
* `-m` names a file for every frame that reaches the screen, one per line: the number of instructions before it, the clock in microseconds, and the bytes of the frame in hex.
* `-l` names a file for the addresses of the last 4096 instructions that have run, the oldest first, written at the end of the run however it has ended. After a double fault without `-l`, the same lines go to stderr. A line holds the number of the instruction, which is the first column of its row in the trace, and its address.
* `-y` names a file with the symbols of the program, as `llvm-nm -n` prints them for the linked program. Every line of `-l` then ends with the symbol that the address belongs to and the distance from its start, as in `1203417 00002a5c start_kernel+0x1c`.

`make -C reftrace` builds two runners from the same source. `asc_reftrace` is the machine with 192 KB of RAM, and `asc_reftrace_8m` the one with 8 MB, the most that fits below the boot ROM; it takes the same options. `make -C reftrace check` checks them with small programs:

* [reftrace/ram.s](reftrace/ram.s) runs on both runners. Each must report its own amount of RAM and reach the last word of it, and `-c` and `-u` must count and stop as described above.
* A run of `ram.s` with `-u` and `-f` must end with success and leave the same screen as the run to the end: `ram.s` never draws, so the screen is the console's and shows the last byte of the text, and the program prints nothing after it.
* [reftrace/last.s](reftrace/last.s) stops the second runner with a double fault. The last lines of the file of `-l`, with the symbols of [reftrace/last.map](reftrace/last.map), must be those of [reftrace/last.expect](reftrace/last.expect), and without `-l` the same lines must go to stderr.
* [reftrace/prompt.s](reftrace/prompt.s) reads the three lines of [reftrace/prompt.in](reftrace/prompt.in) as a shell does and fails if a line is there before its prompt: it must pass with `-p` and fail without.
* The first of two calls in [reftrace/window.s](reftrace/window.s) must count 4 instructions and 4 bus requests with `-j`, and a `return` that the program never reaches must print no count.

When the CPU stops with a double fault, the tool prints the address of the instruction and the trap record. The record names one instruction and not the way to it: run the program with `-l`, and with `-y` if it has a map, to read the calls and the jumps that led there. The same file shows where a program turns when it has not ended within the limit of `-n`. [../asc2-tests/Readme.md](../asc2-tests/Readme.md) describes the exit statuses and the companion files, and [../asc2-tests/Makefile](../asc2-tests/Makefile) builds and runs the tool for the test programs.

## Making a Firmware Image From a Linked Program

```bash
make -C elf2fw
elf2fw/asc_elf2fw path_to_program output_file
```

The program is an ELF file that the linker of [../asc2-tcc/](../asc2-tcc/) or `ld.lld` of [../asc2-llvm/](../asc2-llvm/) has written with its code at `0x80800000` and its variables at `0x80001000`, the two addresses of a firmware image. The tool refuses a program that is linked elsewhere, that does not start at the first instruction of its code, or that is too large for the boot ROM or the RAM. The variables, with and without a starting value, must fit in the RAM after `0x80001000`: 192 KB less one page for `asc_elf2fw`, and 8 MB less one page for `asc_elf2fw_8m`, which is built beside it and is used in the same way. `make -C elf2fw check` converts [elf2fw/bss.c](elf2fw/bss.c), a program with 1 MB of variables, with both: the first must refuse it, and the second must take it. [../asc2-tcc/Readme.md](../asc2-tcc/Readme.md) shows the commands that lead to such a program.

## Making and Reading a Disk Image

```bash
make -C krffs
krffs/asc_krffs make image size_in_kb [file...]
krffs/asc_krffs add image file...
krffs/asc_krffs list image
krffs/asc_krffs get image name output_file
krffs/asc_krffs check image
```

* `make` writes a new image with the given files. A file keeps its name without its directories and the permissions that it has on this computer.
* `add` puts more files into an image, each into the first free room that holds it. The image stays as it was unless every file has found its room.
* `list` prints the size and the name of every file, as `ls` of the machine does.
* `get` copies a file of the image into a file of this computer.
* `check` prints the nodes of the image and ends with an error if the file system is not sound: a node that does not follow the one before it, sizes that do not fit, a name that does not go with its number, or two free nodes side by side.

The format is the one of Rach2's host tools, and the numbers of it come from [../asc2-rach2/sys/fs/krffs_format.h](../asc2-rach2/sys/fs/krffs_format.h), the header of the kernel. [../asc2-rach2/Makefile](../asc2-rach2/Makefile) makes the disks of the machine with this tool, and [../asc2-tests/Makefile](../asc2-tests/Makefile) checks with it what the kernel has left on a disk.
