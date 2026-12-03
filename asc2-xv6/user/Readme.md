The Programs of xv6
===================

This directory contains the programs that xv6 runs in user mode and the small library that they share, ported from the x86 to Alm and built with TinyCC and the assembler of ASC2. The kernel that runs them is in [../](../), and [../Readme.md](../Readme.md) describes it.

## Building

```bash
cd ..
make user
make user-check
make build/fs.img
```

[user.mk](user.mk) is a part of the Makefile of the kernel, which includes it, so the commands run in the directory above this one.

* `make user` compiles every program and links it with the library into an ELF file in `build/user/`.
* `make user-check` runs the two checks of [Checks](#checks).
* `make build/fs.img` makes the disk with the programs and the `README` of xv6 in its root directory. [../Readme.md](../Readme.md) shows how to start the kernel on it.

## Programs

| Program | What it does |
| --- | --- |
| `init` | The first process. It opens the console, starts `sh`, starts it again when it ends, and waits for the processes that have lost their parents. |
| `sh` | The shell: commands with arguments, `<` and `>`, pipes with a bar, lists with `;`, `&` for the background, parentheses, and `cd`. |
| `cat` | Prints files, or what it reads from its input. |
| `echo` | Prints its arguments. |
| `grep` | Prints the lines that match a pattern with `^`, `.`, `*` and `$`. |
| `kill` | Kills the processes with the given numbers. |
| `ln` | Gives a file a second name. |
| `ls` | Lists a directory: the name, the type, the number of the inode, and the size of each file. |
| `mkdir` | Makes directories. |
| `rm` | Removes files. |
| `wc` | Counts the lines, the words and the bytes of files or of its input. |
| `zombie` | Ends while its child, which has ended before it, still waits to be collected, so that `init` has to collect the child. |
| `forktest` | Calls `fork` until the process table is full, then waits for every child. |
| `stressfs` | Writes and reads a file in each of five processes at once. |
| `usertests` | The tests of the kernel; [usertests](#usertests) describes them. |

A program takes about 5 KB on the disk, `sh` 10 KB and `usertests` 35 KB; each has the whole library in it. In memory a small program is five pages, 20 KB: two of instructions, one of variables, the stack and the page that guards it. `forktest` is linked without `printf` and `malloc`, as in xv6, so that the 61 copies that fill the process table take little memory.

## Library

* [usys.s](usys.s): `_start`, the first instructions of a program, and one function for each system call.
* [ulib.c](ulib.c): `strcpy`, `strcmp`, `strlen`, `strchr`, `gets`, `stat` and `atoi`.
* [printf.c](printf.c): `printf` to a file descriptor, with `%d`, `%x`, `%p`, `%s` and `%c`.
* [umalloc.c](umalloc.c): `malloc` and `free`, the allocator of Kernighan and Ritchie over `sbrk`.
* [user.h](user.h): the declarations of all of them.

## What Was Changed and Why

Fourteen programs and `umalloc.c` are the files of xv6, byte for byte. The changes are in the library and in `usertests`.

* The files moved here from the one directory of xv6, where they lay among the files of the kernel. They still include the headers that they share with the kernel, such as `types.h`, `stat.h` and `fcntl.h`, from the directory above.
* [usys.s](usys.s) is written out in the assembly of Alm. xv6 had one macro of the C preprocessor that made every function; the assembler here has no macros, so each function is three lines, with the number of its call from `syscall.h`:

    ```asm
    write:
        li 16 r0
        int 0x40
        ret
    ```

    The arguments are on the stack, where TinyCC has pushed them, and the kernel reads them there. [../Readme.md](../Readme.md) describes the call from the side of the kernel.
* A program starts at `_start` of [usys.s](usys.s), since the linker of TinyCC takes the symbol of that name as the entry; the linker of xv6 was told to take `main`. `exec` leaves `argc` and `argv` on the stack as `main` wants them, so `_start` is a `call main`. A `main` that returns goes on to `exit`. In xv6 such a program ran into a fault.
* A program is linked at `0x00400000`, the address that the linker gives a program, and not at 0. Page 0 belongs to no process, so the use of a null pointer is a fault and not a read of the first instructions.
* `memset` and `memmove` left [ulib.c](ulib.c). The runtime library of TinyCC has both, and the compiler itself calls them for the copy of a structure. `memset` of xv6 was a string instruction of the x86. [user.h](user.h) declares `memmove` with the unsigned count that the library gives it.
* `printf` takes its arguments with `stdarg.h`. xv6 walked up the stack from the address of its first argument.

## usertests

`usertests` runs 35 tests of the system calls, one after another, and ends with `ALL TESTS PASSED`; a test that fails prints why and stops the run. It leaves the file `usertests.ran` behind and refuses to run a second time on the same disk. Some tests make the kernel print: a line with `kill proc` for each child that a test sends into a fault on purpose, and `allocuvm out of memory` when a test asks for more memory than there is.

It needs the machine with 8 MB of RAM. Its own `forktest` fills the process table with copies of `usertests`, 61 processes of 19 pages each, and `sbrktest` grows one process by 4 MB.

### What Was Cut

The disk of this port has the 1000 blocks of xv6 and its largest file the same 140 blocks, so every test of the file system runs with the sizes of xv6. The RAM is smaller than that of the PC, 8 MB against 224 MB, and one number follows from it:

* `sbrktest` grows the process to 4 MB above its start, half of the RAM, where xv6 grew it to the address of 100 MB. The ten children that ask for the same amount at once still run the machine out of memory, which is what that part of the test needs: the first one gets its 4 MB and the others fail.

Nothing else was left out. `mem` takes all the memory that the machine has, whatever its amount.

### What Was Changed

Three tests rest on the machine:

* `validatetest` makes the system call `sleep` with the stack pointer at an address that it wants the kernel to refuse. In xv6 the step was `asm` in C; here it is `validateint` of [usertests_asm.s](usertests_asm.s). xv6 tried every page from 0 to 1.1 MB: the program, and what is above it. A program starts at `0x00400000` here, so the test tries page 0, the last page below the program, and then 1.1 MB from the start of the program up. xv6 let the child sleep and never read what the call returned; here the child writes a byte to a pipe when the call fails, and for an address outside the program the parent waits for that byte. An address inside the program is one the kernel may take, so its child is killed. The `link` of the test names `README`, a file that exists, so that only the bad pointer can make it fail.
* `uio` checks that a program cannot reach the IO ports. xv6 wrote and read the ports of the clock of the PC; here `readport` of [usertests_asm.s](usertests_asm.s) reads the mask of the interrupt controller, and the chip raises the exception of a privileged instruction, for which the kernel kills the child.
* `sbrktest` reads the addresses of the kernel from `0x80000000` up in 40 children. On the x86 each read was a page fault; here the chip raises a bus error for an address of the kernel in user mode. The test is as it was, and each child is killed.

### What Was Added

* `noloadtest` writes two files that `exec` must refuse and has a child `exec` each: `noload`, an ELF header with no program header, and `partload`, whose one part gives two of the four bytes of the instruction at its entry. xv6 committed to such a file, and the child faulted at its entry; the kernel now refuses both, and the child says so through a pipe. The test makes the files in a directory of its own, `noloaddir`, and removes it on every path, so that it writes no file of the disk's.

### How Long It Takes

On the emulator one run retires about 6.6 billion instructions. `bigdir` takes two thirds of them: it gives a file 500 names in one directory and removes them again, and xv6 reads a directory entry by entry from its start for every name that it looks up or adds. The other 34 tests take about 2 billion together. The longest tests:

| Test | Instructions |
| --- | --- |
| `bigdir` | about 4.5 billion |
| `concreate` | about 430 million |
| `sharedfd` | about 260 million |
| `createtest` | about 210 million |

## Checks

`make user-check` in the directory above runs two checks and prints a line for each thing that has passed.

* The numbers of [usys.s](usys.s) against `syscall.h`: every call of the header must have a function that loads its number into `r0`, and no function may load another number.
* [elfcheck.c](elfcheck.c) on every program. It runs on the computer that builds xv6 and asks of each file what `exec` of the kernel will ask before it runs it: the magic number, each part of the program at or above `0x00400000` and below the kernel, no part longer in the file than in memory, every byte of a part inside the file, room for the stack, and an entry on a multiple of 4 with all four bytes of its instruction in a part that runs, among the bytes that the file gives that part. Two more rules are not of `exec`: the file is for Alm, and it is no larger than the largest file of the disk, 71680 bytes. The check must then refuse two programs, each for its own reason: `refused`, `echo` linked at the address 0, and `partial`, `echo` with its first part cut to end two bytes into the instruction at its entry. It makes them and their logs in a scratch directory under `build/tmp`, removed on every exit.

These checks do not run the programs. [../Readme.md](../Readme.md) shows a run of the kernel on the disk with lines typed to the shell.
