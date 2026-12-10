ASC2 SDK for Linux
==================

The SDK builds, runs, and debugs programs for ASC2, a 32-bit teaching computer with the Alm instruction set. It includes the tools and disks needed to boot Rach2, xv6, and Linux in an emulator.

## Install

Run `uname -m` on the computer where you will use the SDK. Choose `linux-x86_64` for `x86_64`, or `linux-arm64` for `aarch64`. Both packages require glibc 2.28 or later.

Put the one matching `.tar.xz` archive in a directory you can write to. From that directory, run:

```sh
tar -xf ./asc2-sdk-*-linux-*.tar.xz
cd ./asc2-sdk
sdk=$(pwd -P)
. ./env.sh
```

The last command puts the tools on the `PATH` of this terminal. You can also set `PATH` yourself:

```sh
export PATH="$sdk/bin:$PATH"
```

In a new terminal, change to the unpacked directory and run `. ./env.sh` again. For a permanent setup, put the `export` line in your shell's startup file with the full path to the directory in place of `$sdk`. If you move the SDK, update that path.

## Check the Installation

```sh
asc2-sdk-check
```

The check builds the examples in a temporary directory, runs them, boots all three systems, and starts GDB and LLDB. Its last line on success is `passed`.

## Run a First Program

From the unpacked SDK directory, make a working copy. Keep this terminal open for the examples below. Each example starts with a `cd` that works from anywhere in this terminal.

```sh
sdk=$(pwd -P)
work=$(mktemp -d "$HOME/asc2-work.XXXXXX")
cp -R "$sdk/examples" "$sdk/alm" "$sdk/images" "$work/"
chmod -R u+rwX "$work"
```

Assemble `hello.s` and open it in the terminal emulator:

```sh
cd "$work/examples/bare"
asa hello.s hello-s.bin
asc hello-s.bin
```

The console prints `Hello from Almurut II!` and echoes what you type. Press `Ctrl+C` to leave.

Build `hello.c` with TinyCC and run it without a screen:

```sh
cd "$work/examples/bare"
make hello-tcc.bin
asc_reftrace -q -o hello-tcc.txt hello-tcc.bin
cat hello-tcc.txt
```

```text
Hello from C!
1000000000000 / 7 = 142857142857
```

`make run` in this directory also builds and runs the assembly program and the Clang and GCC versions. Its `Makefile` gives the compiler and linker commands.

## Boot an Operating System

**Rach2.** Build two programs, add them to a copy of the Rach2 disk, and boot it:

```sh
cd "$work/examples/rach2"
make
asc -d disk.img ../../images/rach2/rach2.bin
```

At the `$` prompt, type `hello ASC2`, then `cat hello.txt`. Each prints `Hello, ASC2!`. `hello-s` runs the assembly program. Press `Ctrl+C` to leave. Keep a separate copy of `disk.img` if you want to keep your files across a rebuild or `make clean`.

**xv6.** Boot the 8 MB emulator with your working copy of the xv6 disk:

```sh
cd "$work"
asc_8m -d images/xv6/fs.img images/xv6/xv6.bin
```

After `init: starting sh`, type `ls` at the `$` prompt. Press `Ctrl+C` to leave.

**Linux.** Build a C program linked with musl and boot the BusyBox disk in QEMU:

```sh
cd "$work/examples/linux"
make
qemu-system-alm -M asc2,max-retired=0 -m 8M -nographic -drive file=disk.img,format=raw -bios ../../images/linux/loader.bin
```

At the guest's `#` prompt, enter these commands:

```text
# take hello
# ./hello one two
Hello from Linux on Alm!
argument 1: one
argument 2: two
```

`take` copies the program appended to the disk into the guest's current directory. Type `halt` to shut Linux down. To leave QEMU from its terminal, press `Ctrl+A`, then `x`. Back in the same example directory, `qemu-alm hello-s` runs the assembly example directly on the Linux host and prints `Hello from assembly!`.

## Debug a Program

Build the Clang example with its debugging information. GDB reads symbols from the ELF file and starts the emulator with the firmware image:

```sh
cd "$work/examples/bare"
make hello-clang.bin
alm-elf-gdb -q -ex 'target remote | asc_gdb hello-clang.bin' hello-clang.elf
```

```text
(gdb) break main
(gdb) continue
(gdb) print divisor
$1 = 7
(gdb) info registers cr0
(gdb) kill
(gdb) quit
```

For LLDB, start the server first. Wait for `Waiting for a debugger on port 1234` before starting LLDB:

```sh
cd "$work/examples/bare"
asc_gdb -g 1234 hello-clang.bin &
alm-lldb -o 'target create hello-clang.elf' -o 'gdb-remote 127.0.0.1:1234'
```

```text
(lldb) breakpoint set -n main
(lldb) continue
(lldb) target variable divisor
(lldb) register read cr0
(lldb) process kill
(lldb) quit
```

Both sessions stop at `main`. The value of `divisor` is 7.

## Tools

| Tools | Use | Command to try |
| --- | --- | --- |
| `asa`, `alm-tcc`, `alm-clang`, `alm-elf-gcc` | Assemble or compile for Alm | `make -C "$work/examples/bare" run` |
| `alm-ld.lld`, `alm-llc`, `alm-llvm-*`, `alm-elf-as`, `alm-elf-ld`, `alm-elf-ar`, `alm-elf-ranlib`, `alm-elf-nm`, `alm-elf-objdump` | Link programs and inspect code, objects, and libraries | `alm-llvm-objdump -d "$work/examples/bare/hello-clang.elf"` |
| `asc`, `asc_8m` | Run the terminal emulator with 192 KB or 8 MB of RAM | `asc "$work/examples/bare/hello-s.bin"` |
| `asc_reftrace`, `asc_reftrace_8m`, `asc_reftrace_tang` | Run without a screen and record the execution | `asc_reftrace -q -c "$work/examples/bare/hello-tcc.bin"` |
| `qemu-system-alm`, `qemu-alm` | Run a whole machine or one Linux program | `qemu-alm "$work/examples/linux/hello" one two` |
| `asc_gdb`, `asc_gdb_8m`, `alm-elf-gdb`, `alm-lldb` | Start a debug server or a debugger | `alm-elf-gdb --version` |
| `asc_elf2fw`, `asc_elf2fw_8m` | Convert a linked ELF program to firmware | `asc_elf2fw "$work/examples/bare/hello-clang.elf" "$work/test.bin"` |
| `asc_krffs`, `xv6-mkfs` | Inspect or make system disks | `asc_krffs list "$work/images/rach2/system.img"` |
| `alm-elf2flt` | Convert an ELF prepared for Linux without the MMU | `alm-elf2flt` prints the arguments |
| `make`, `asc2-sdk-check` | Build the examples or check the installation | `make --version` |

## Troubleshooting

* `command not found` or `env.sh: change to the folder of the SDK first` means the terminal has not found the installed tools. Change to the unpacked directory, run `. ./env.sh`, and run `command -v asa`.
* An error naming a missing `GLIBC_` version comes from the host's C library. Check its version with `getconf GNU_LIBC_VERSION`. These packages are for glibc Linux. Alpine uses musl.
* If the emulator's panels are clipped, enlarge the terminal or reduce its font size. Use `asc_reftrace` for a run without a terminal screen.
* If the check reports a path it cannot use, choose an absolute temporary directory and an SDK path without a double quote, dollar sign, backslash, or backquote. Spaces are supported.
* For a failed check, include the diagnostic, the command output, and the SDK's `VERSION` file in an [issue](https://github.com/toksaitov/asc2-project/issues).

The platform Readme links to the instruction set, the operating systems, and the manuals for the individual tools. [ASC2 platform](https://github.com/toksaitov/asc2-project#readme)
