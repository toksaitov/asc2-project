ASC2 SDK
========

The ASC2 SDK is one folder with the tools that build, run and debug programs for ASC2, a 32-bit teaching computer: an assembler, three C compilers, two emulators, two debuggers and `make`, with three operating systems ready to boot. Nothing is built or installed and no administrator is asked: unpack the folder, put its `bin` on the `PATH`, and work.

## Install

Download the archive for your computer from the [release page](https://github.com/toksaitov/asc2-project/releases), unpack it where you like, and run the script `env.sh` of the folder in the terminal.

On Linux the archive is `linux-x86_64` for a PC and `linux-arm64` for a 64-bit Arm computer:

```bash
tar -xf asc2-sdk-*-linux-x86_64.tar.xz
. asc2-sdk/env.sh
```

The script puts the folder's `bin` at the front of the `PATH` of the terminal that runs it, changes nothing else, and says so:

```
ASC2 SDK: /home/you/asc2-sdk/bin is on the PATH of this terminal
```

A new terminal needs the script again. To have the tools in every terminal, add this line to `~/.bashrc`, or to `~/.zshrc` if your shell is zsh, with the place of your folder in it:

```bash
export PATH="$HOME/asc2-sdk/bin:$PATH"
```

The folder may be moved or renamed at any time; the `PATH` must then name its new place.

## Check

```bash
asc2-sdk-check
```

The check builds the examples, runs them on both emulators, boots the three systems and debugs a program. It prints a line for each step and takes a few minutes:

```
The SDK in /home/you/asc2-sdk
ok  make builds every example
ok  hello-s.bin runs in asc_reftrace and in qemu-system-alm
...
passed
```

A step that fails prints `FAILED` and the output of the command that failed; see [When Something Refuses to Start](#when-something-refuses-to-start).

## A First Program

The examples are in `examples/`, a folder for each system. `examples/bare` is for the machine alone, with no operating system. Its first program, `hello.s`, is in assembly:

```bash
cd asc2-sdk/examples/bare
asa hello.s hello-s.bin
asc hello-s.bin
```

`asa` is the assembler: it makes `hello-s.bin`, an image that the machine starts from. `asc` is the emulator: it shows the CPU on the left, the console of the machine in the middle and its memory on the right. The program prints `Hello from Almurut II!` on the console and then prints back what you type. `ctrl+c` leaves the emulator, and `ctrl+z` pauses it; while it is paused, `s` runs one instruction.

`asc_reftrace` is the same machine with no screen, for scripts. It writes the console to a file. `hello.s` never ends, so `-u` ends the run when the console has shown a text:

```bash
asc_reftrace -q -u "Almurut II!" -o hello-s.txt hello-s.bin
cat hello-s.txt
```

```
Hello from Almurut II!
```

The same folder has `hello.c`. A C program for the bare machine is linked with two files of `alm/bare`: `start.o`, the first instructions, which set the stack and call `main`, and `console.o`, which prints a byte. TinyCC, `alm-tcc`, compiles and links it, and `asc_elf2fw` turns the linked program into an image:

```bash
alm-tcc -c -o hello-tcc.o hello.c
alm-tcc -nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000 -o hello-tcc.elf ../../alm/bare/start.o hello-tcc.o ../../alm/bare/console.o -ltcc1
asc_elf2fw hello-tcc.elf hello-tcc.bin
asc_reftrace -q -o hello-tcc.txt hello-tcc.bin
cat hello-tcc.txt
```

```
Hello from C!
1000000000000 / 7 = 142857142857
```

`make` in the folder runs these commands and the ones for the other two compilers, clang (`alm-clang`) and GCC (`alm-elf-gcc`); the [Makefile](examples/bare/Makefile) is short and shows them all. `make run` runs the four images, and `make clean` removes what was built.

QEMU runs an image too, many times faster than `asc`, with the console in the terminal:

```bash
qemu-system-alm -M asc2 -nographic -bios hello-tcc.bin
```

## Rach2, xv6 and Linux

Three systems are in `images/`, each with its disk. The emulators write to the disk they are given, so work on a copy.

Rach2 is the small system written for this machine. `examples/rach2` has a program in C and one in assembly for it; `make` builds them and puts them on a copy of the system's disk, `disk.img`:

```bash
cd asc2-sdk/examples/rach2
make
asc -d disk.img ../../images/rach2/rach2.bin
```

At the prompt `$`, type `hello`, then `ls` for the other programs, and `tour` for a show. `make run` types the lines of `session.in` instead and prints the console.

xv6 is the teaching system of MIT. It needs the machine with 8 MB of RAM, `asc_8m`:

```bash
cd asc2-sdk
cp images/xv6/fs.img fs.img
asc_8m -d fs.img images/xv6/xv6.bin
```

Linux boots to the shell of BusyBox. `examples/linux` has a program in C, which uses the C library musl, and one in assembly; `make` builds them and puts the first on a copy of the system's disk:

```bash
cd asc2-sdk/examples/linux
make
qemu-system-alm -M asc2,max-retired=0 -m 8M -nographic -drive file=disk.img,format=raw -bios ../../images/linux/loader.bin
```

At the prompt `#`, `take hello` copies the program from the disk, and `./hello` runs it:

```
# take hello
# ./hello
Hello from Linux on Alm!
```

`ctrl+a`, then `x`, leaves QEMU. `asc_8m -d disk.img ../../images/linux/loader.bin` boots the same disk in the emulator with the screen; it takes about a minute to reach the prompt. On a Linux computer `qemu-alm hello` runs the program at once, with no kernel of Alm.

## Debug a Program

`asc_gdb` is the emulator with a debug server. GDB starts it by itself:

```bash
cd asc2-sdk/examples/bare
make
alm-elf-gdb -ex "target remote | asc_gdb hello-clang.bin" hello-clang.elf
```

```
(gdb) break main
(gdb) continue
(gdb) print divisor
$1 = 7
(gdb) info registers cr0
(gdb) kill
(gdb) quit
```

LLDB connects to a port, so the server is started first, here in the background:

```bash
asc_gdb -g 1234 hello-clang.bin &
alm-lldb -o "target create hello-clang.elf" -o "gdb-remote 1234"
```

```
(lldb) breakpoint set -n main
(lldb) continue
(lldb) target variable divisor
(lldb) register read cr0
(lldb) process kill
(lldb) quit
```

In both debuggers the program is started with `continue`, never with `run`: the machine waits at its first instruction.

## The Tools

| Name | What it is | Try |
|---|---|---|
| `asa` | the assembler | `asa hello.s hello.bin` |
| `alm-tcc` | TinyCC, a small and fast C compiler | `alm-tcc -c hello.c` |
| `alm-clang` | clang, with the linker `alm-ld.lld` and the `alm-llvm-` tools | `alm-clang -O2 -c hello.c` |
| `alm-elf-gcc` | GCC, with `alm-elf-as`, `alm-elf-ld` and the other `alm-elf-` tools | `alm-elf-gcc -O2 -ffreestanding -c hello.c` |
| `asc`, `asc_8m` | the emulator with a screen, with 192 KB and with 8 MB of RAM | `asc hello.bin` |
| `asc_reftrace`, `asc_reftrace_8m` | the same emulator with no screen | `asc_reftrace -q -o out.txt hello.bin` |
| `qemu-system-alm` | QEMU, a fast emulator | `qemu-system-alm -M asc2 -nographic -bios hello.bin` |
| `qemu-alm` | QEMU for one Linux program, on Linux alone | `qemu-alm hello` |
| `asc_gdb`, `asc_gdb_8m` | the emulator with a debug server | `asc_gdb -g 1234 hello.bin` |
| `alm-elf-gdb`, `alm-lldb` | the debuggers | see above |
| `asc_elf2fw`, `asc_elf2fw_8m` | make an image of a linked program | `asc_elf2fw hello.elf hello.bin` |
| `asc_krffs` | makes, lists and changes a disk of Rach2 | `asc_krffs list disk.img` |
| `xv6-mkfs` | makes a disk of xv6 | `xv6-mkfs fs.img file...` |
| `alm-elf2flt` | makes a program for Linux without the MMU | `alm-elf2flt program program.flt` |
| `make` | GNU Make | `make` |
| `asc2-sdk-check` | the check of the SDK | `asc2-sdk-check` |

The tools of the platform, from `asa` to `alm-elf2flt`, print their usage when they are started with no arguments; clang, GCC, the debuggers, QEMU and `make` print theirs with `--help`.

## When Something Refuses to Start

* `command not found`: the `PATH` of this terminal does not name the folder. Run `. asc2-sdk/env.sh` again.
* `env.sh: change to the folder of the SDK first`: a plain `sh` cannot tell where the script is. Change to the folder and run `. ./env.sh`.
* `version 'GLIBC_2.28' not found`: the Linux system is older than the SDK serves. It needs glibc 2.28 or later: Debian 10, Ubuntu 18.10, RHEL 8 and their successors.
* `asc` shows nothing or complains about the terminal: it needs a terminal of at least 80 by 24 characters, and it does not run in a pipe. Use `asc_reftrace` there.
* The check fails: send the lines from `FAILED` on, with the file `VERSION` of the folder, to the [issues page](https://github.com/toksaitov/asc2-project/issues).

## Read More

The SDK is built from [asc2-project](https://github.com/toksaitov/asc2-project), which has the sources of every tool here and their documents:

* [the platform](https://github.com/toksaitov/asc2-project#readme): the computer, its instruction set Alm, and how the parts fit together;
* [the assembler](https://github.com/toksaitov/asc2-project/tree/main/asc2-assembler) and the instructions of Alm;
* [the emulator](https://github.com/toksaitov/asc2-project/tree/main/asc2-emulated) and the devices of the machine;
* [Rach2](https://github.com/toksaitov/asc2-project/tree/main/asc2-rach2), [xv6](https://github.com/toksaitov/asc2-project/tree/main/asc2-xv6) and [Linux](https://github.com/toksaitov/asc2-project/tree/main/asc2-linux);
* [the tests](https://github.com/toksaitov/asc2-project/tree/main/asc2-tests), which run everything above.
