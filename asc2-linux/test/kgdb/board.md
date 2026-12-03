kgdb on the Board
=================

This is the session of [run.sh](run.sh) on the board. The kernel with kgdb boots from the flash of the bridge on the 8 MB build of the Tang Nano 20K, and GDB on the computer of the bench debugs it through the raw mode of the bridge's console. The kernel, its disk and the GDB scripts are those of `run.sh`, so GDB prints the lines of [run.expect](run.expect). The commands run in `asc2-linux/`.

## The Bench

* The Tang Nano 20K with the design of `make build-8m`, and a Waveshare RP2350-Tiny as its bridge, wired as [../../../asc2-targets/tang-nano-20k/Readme.md](../../../asc2-targets/tang-nano-20k/Readme.md) says. Only that build gives the chip the 8 MB of RAM that the kernel needs. The DE10-Lite has no 8 MB build and takes no part; nothing here writes the flash of an FPGA board.
* On the computer of the bench: Python 3, `apio`, `picotool`, the Pico SDK with the arm-none-eabi GCC, and `alm-elf-gdb`, which `make -C ../asc2-gdb` builds, or `make -C ../asc2-gdb MAKEINFO=true` on a computer without texinfo's `makeinfo`, such as a Mac ([../../../asc2-gdb/Readme.md](../../../asc2-gdb/Readme.md)).

## The Files

| File | Made by | What it is |
|---|---|---|
| `test/kgdb/build/clang/vmlinux` | `sh test/kgdb/build.sh CC=clang` | the kernel with its symbols, which GDB reads |
| `test/kgdb/build/clang/disk.img` | the same run of `build.sh` | the boot disk: a sector with the loader's header and the command line, then the kernel |
| `boot/build/loader.bin` | `make -C boot`, which `build.sh` runs | the loader, which reads the kernel from the disk |
| `../asc2-bridge/firmware/build-tiny/bridge.uf2` | `cmake` and `make` below | the bridge, built with the number of sectors of the disk |
| `../asc2-targets/tang-nano-20k/build/apio-8m/_build/default/hardware.fs` | `make build-8m` | the design of the FPGA |
| `test/kgdb/[1-7]-*.gdb` | the tree | the scripts of the session |
| `test/kgdb/lines.sh` | the tree | the filter of GDB's output that `run.sh` uses too |
| `test/kgdb/build/clang/kernel.sha256` | `shasum` below, where the kernel is built | the paths and SHA-256 of `vmlinux`, `disk.img` and `loader.bin` |
| `test/kgdb/build/board/files.sha256` | `shasum` below, on the bench before anything is loaded | the paths and SHA-256 of the five files that the board and GDB take |

`build.sh` needs the clang of [../../../asc2-llvm/](../../../asc2-llvm/) built first, as [../../Readme.md](../../Readme.md) says. It prints the number of sectors of the disk, and refuses a disk of more than 920, the most that the flash of the RP2350-Tiny holds beside the bridge's firmware. `vmlinux` and `disk.img` must come from the same run: GDB reads the symbols of the kernel that the board runs. Where the kernel is built, the SHA-256 of its three files go into a record beside them:

```bash
sh test/kgdb/build.sh CC=clang
shasum -a 256 test/kgdb/build/clang/vmlinux test/kgdb/build/clang/disk.img boot/build/loader.bin > test/kgdb/build/clang/kernel.sha256
```

`sha256sum` takes the place of `shasum -a 256` on a computer that has no `shasum`, here and below. When the kernel is built on another computer than the bench, the three files and `kernel.sha256` are copied to the same paths on the bench, and the copies are checked against the record:

```bash
shasum -a 256 -c test/kgdb/build/clang/kernel.sha256
```

It prints `OK` after each of the three paths and ends with the status 0. A copy that differs from the file that was built is `FAILED`, and the status is 1.

## Building on the Bench

The design of the FPGA and the bridge are built on the bench, and neither is loaded until the record below has it. The design:

```bash
(cd ../asc2-targets/tang-nano-20k && make build-8m)
```

The bridge is built with the disk's number of sectors, since `disk put` takes only an image of the disk's size, and it has the raw mode of the console:

```bash
SECS=$(( $(wc -c < test/kgdb/build/clang/disk.img) / 4096 ))
cmake -S ../asc2-bridge/firmware -B ../asc2-bridge/firmware/build-tiny -DPICO_SDK_PATH=$HOME/pico/pico-sdk -DPICO_BOARD=waveshare_rp2350_tiny -DDISK_SECS=$SECS
make -C ../asc2-bridge/firmware/build-tiny
```

The record of the session has the paths and SHA-256 of the five files, written before anything is loaded:

```bash
mkdir -p test/kgdb/build/board
shasum -a 256 test/kgdb/build/clang/vmlinux test/kgdb/build/clang/disk.img boot/build/loader.bin ../asc2-bridge/firmware/build-tiny/bridge.uf2 ../asc2-targets/tang-nano-20k/build/apio-8m/_build/default/hardware.fs > test/kgdb/build/board/files.sha256
cat test/kgdb/build/board/files.sha256
```

Its first three lines are those of `kernel.sha256`. A report of the session gives the record with `gdb.out`.

## Loading the Board

The board gets its power and its design first, and the bridge gets its power after that. The design goes into the FPGA and leaves its flash alone:

```bash
(cd ../asc2-targets/tang-nano-20k && apio upload -p build/apio-8m)
```

Then the bridge and the disk:

```bash
picotool load -f -x ../asc2-bridge/firmware/build-tiny/bridge.uf2
python3 -I ../asc2-bridge/host/bridge.py cmd stat
python3 -I ../asc2-bridge/host/bridge.py disk put test/kgdb/build/clang/disk.img
```

The `stat` line has `disk_size=` with the size of `disk.img` in bytes, 4096 times `SECS`. `disk put` ends with no message; it refuses an image of another size.

## Booting to kgdb

```bash
python3 -I ../asc2-bridge/host/bridge.py run boot/build/loader.bin
```

The console shows `loader: starting the kernel`, the kernel's start with `Kernel command line: kgdboc=ttyS0,115200 kgdbwait rdinit=/kgdb-init` and `almda: N sectors of 4096 bytes`, where N is `SECS`, and ends with:

```text
KGDB: Registered I/O driver kgdboc
KGDB: Waiting for connection from remote gdb...
```

The kernel now waits in kgdb. `ctrl+]` leaves the terminal and the chip goes on waiting.

## The Session

GDB runs the scripts in the order of their names, each in a file of its own, since a refused command ends the file it is in. `bridge.py raw` switches the console into the raw mode and carries GDB's bytes until GDB ends and the port closes:

```bash
../asc2-gdb/build/bin/alm-elf-gdb -nx -batch test/kgdb/build/clang/vmlinux -ex 'target remote | python3 -I ../asc2-bridge/host/bridge.py raw' -x test/kgdb/1-wait.gdb -x test/kgdb/2-steps.gdb -x test/kgdb/3-iret.gdb -x test/kgdb/4-entry.gdb -x test/kgdb/5-restore.gdb -x test/kgdb/6-open.gdb -x test/kgdb/7-sp.gdb > test/kgdb/build/board/gdb.out 2>&1; echo "gdb: $?"
grep -v -E '^(open|int3|invalid): ' test/kgdb/run.expect > test/kgdb/build/board/gdb.expect
sh test/kgdb/lines.sh test/kgdb/build/board/gdb.out | diff -u test/kgdb/build/board/gdb.expect -; echo "diff: $?"
shasum -a 256 -c test/kgdb/build/board/files.sha256
```

The session has passed when it prints `gdb: 0`, then `diff: 0` with no line of `diff` before it, then `OK` after each of the five paths of the record; `run.sh` too passes only when GDB's status is 0 and its lines are those of `run.expect`. GDB in batch mode ends with the status 1 when its last script, `7-sp.gdb`, fails, and the last two commands of that script, which give `r4` back and detach, print no line for `diff` to see. [lines.sh](lines.sh) picks the lines of the session out of GDB's output as `run.sh` does, and `diff` prints nothing when they are the lines of `run.expect` before its statuses. The record, checked again, shows that the board and GDB took the files that it names. The scripts and what they print:

| Script | What it does | What it prints |
|---|---|---|
| `1-wait.gdb` | the stop at the compiled-in breakpoint of `kgdbwait`, and `continue` to the `sysrq` stop that `/kgdb/open` asks for | `= wait 4`, `= sysrq 4` |
| `2-steps.gdb` | `stepi` through `kgdb_steps`: `cmp`, an untaken and a taken branch, `jmp r1`, `call`, `ret`, `pop ip`, a call to itself, and a breakpoint hit and stepped over; a checksum of the 19 words of `kgdb_steps` before and after; then `stepi` over `mov flags r0` and `cli` of `kgdb_irqs`, the save of the interrupt flag at the `sysrq` stop, which has interrupts on, and `continue` to an interrupt after the restore's `sti` and to the end | `= text`, the ten lines of the steps, `= text` with the same checksum, `= save flags +4 i 1 of 1`, `= cli +8 i 0`, `= irq after sti 1`, `= wait end +36` |
| `3-iret.gdb` | a `stepi` over `iret`, refused, and ip stays | `warning: Remote failure reply: E22`, `= iret +68` |
| `4-entry.gdb` | a breakpoint at `handle_exception`, refused | `Cannot insert breakpoint 5.` |
| `5-restore.gdb` | a breakpoint at `restore_all_t`, refused | `Cannot insert breakpoint 6.` |
| `6-open.gdb` | the registers of the `sysrq` stop back, the stop at `sys_openat` with its backtrace to the trap frame, and a `stepi` over the user-copy load that takes a page fault | `= openat 0`, the `= bt` and `= in` lines, `= load 0 cr2 0`, `= loaded 0 r3 6374652f cr2 1` |
| `7-sp.gdb` | a `P` and a `G` that move sp at the trap in kernel mode, then `detach` | `= P sp 1 ksp 1`, `= G sp 1 ksp 1 r4 00001234` |

`run.expect` has the exact lines. After the detach the kernel goes on to the shell.

## After the Detach

The bridge drops the console's output while no host holds its port, so the lines of `init.sh` after the detach do not reach the bench. The shell runs the two programs again:

```bash
python3 -I ../asc2-bridge/host/bridge.py term
```

Return shows the prompt `# `. Typed at it:

```sh
/kgdb/int3; echo "int3: $?"
/kgdb/invalid; echo "invalid: $?"
```

The shell answers:

```text
Trace/breakpoint trap
int3: 133
Illegal instruction
invalid: 132
```

`int3: 133` and `invalid: 132` are the last lines of `run.expect`: 128 and the number of SIGTRAP, 5, for the program that executes `int 3`, and of SIGILL, 4, for the one with an invalid word. `ctrl+]` leaves.

## The Disk Count

The bridge counts the disk commands since it started:

```bash
python3 -I ../asc2-bridge/host/bridge.py cmd stat
```

For the disk of 896 sectors, the line has `disk_reads=916` and `disk_errors=2`. The loader reads 896 sectors: the sector 0, and then the 895 of the kernel, each through its page at `0x1000` and copied to its place, since the kernel lies at `0x30000`, past the 192 KB that the bridge reaches (`boot/loader.s`). The driver of the disk (`linux/drivers/block/alm_disk.c`) finds the size of the disk by reading sectors until the disk refuses one: it reads 19 and is refused 1024 and 896. The kernel then reads the sector 0 once more, when it looks for partitions. The two refusals are the only errors. The line has `read_sum_errors=0` too: a sector whose sums differ is read again, by the loader or by the driver, and each such read adds one to `disk_reads` and to `read_sum_errors`.
