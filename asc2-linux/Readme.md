Linux for ASC2
==============

This directory holds the port of Linux 6.18.65 to ASC2, the AUCA Simple Computer 2, a 32-bit teaching computer built around the Almurut II SoC with the instruction set Alm. It builds two kernels with the clang of [../asc2-llvm/](../asc2-llvm/). The kernel with the MMU gives each process its own page tables, shares the pages of a `fork` until one side writes, and runs BusyBox 1.38.0 linked with the musl of [../asc2-musl/](../asc2-musl/). The kernel without the MMU runs programs in the flat format under a small shell of its own. Both boot to their shells on the chip in Verilator behind 8 MB of RAM and on the Tang Nano 20K with 8 MB of RAM. The overview of the whole platform is in [../Readme.md](../Readme.md).

A kernel of Linux does not fit in the 256 KB of the boot ROM. It lies on the disk, and the boot ROM holds a loader that reads it into RAM and starts it. The directory holds the loader and its disk:

* [boot/loader.s](boot/loader.s): the loader, a firmware image for the boot ROM. Its first comment is the full description of the disk, of RAM while the loader runs, and of what the kernel finds when it starts.
* [boot/mkdisk.sh](boot/mkdisk.sh): makes the disk from a kernel, its two addresses, and its command line.
* [boot/payload.s](boot/payload.s): a program in the place of the kernel, which checks how it was loaded and prints what the loader has given it. [boot/payload.expect](boot/payload.expect) is what it must print.
* [boot/Makefile](boot/Makefile): builds the loader and checks it.

The kernel itself is Linux 6.18.65 with a port to Alm. Its archive stays outside the repository, and the directory holds what the port adds:

* [linux/](linux/): the new files, under the paths that they have in the kernel's tree; [linux/arch/alm/](linux/arch/alm/) is the architecture, and [linux/drivers/](linux/drivers/) holds the drivers of the devices.
* [patches/](patches/): the changes to the files that all architectures share, applied in the order of their names; a patch that names a file of `arch/alm`, such as `mmu.patch`, changes the port's own files and is applied after the copy of `linux/`.
* [tools/copy-lib.sh](tools/copy-lib.sh): copies the functions of division from the runtime library of clang, `asc2-llvm/lib`, into the port, and checks the copy.
* [test/entry/](test/entry/): the test of the kernel's first instructions and of its way in and out of a trap.
* [test/init/](test/init/): the `/init` of the test of the boot, a program in the flat format made by hand, and the list of its initramfs.
* [test/drivers/](test/drivers/): the `/init` of the test of the drivers, made in the same way, the line that the test types, and the lines that the console must show.
* [test/drivers/standin/](test/drivers/standin/): the test of the drivers without the kernel around them.
* [test/mmu/](test/mmu/): the test of the memory code, with a stand-in for the rest of the kernel, and in [test/mmu/init/](test/mmu/init/) the `/init` of the test of the kernel with the MMU, a static ELF program, and the list of its initramfs.
* [user/busybox.config](user/busybox.config): the options of BusyBox, the shell and tools of the kernel with the MMU.
* [rootfs/](rootfs/): the root file system of the kernel with the MMU, BusyBox, the files of [rootfs/etc/](rootfs/etc/) and the command of [rootfs/bin/](rootfs/bin/), as an initramfs list and as an ext2 image.
* [Makefile](Makefile): builds the kernel and runs the tests.

The kernel without the MMU runs a program from a file in the flat format, which the kernel can load at any address. The programs and what makes their files:

* [user/](user/): `init`, the shell `sh`, `hello`, `sleep`, `badaddr` and `restart`, the linker script [user/flat.ld](user/flat.ld), and [user/initramfs.list](user/initramfs.list), the list of the files of the first file system. Programs below describes them.
* [tools/elf2flt/alm-elf2flt.c](tools/elf2flt/alm-elf2flt.c): turns a linked program into a flat file. [Flat Format](#flat-format) below describes the file.
* [linux/arch/alm/include/asm/flat.h](linux/arch/alm/include/asm/flat.h): the part of the format that belongs to Alm, for the kernel and for `alm-elf2flt` alike.
* [linux/tools/include/nolibc/arch-alm.h](linux/tools/include/nolibc/arch-alm.h): the system call and the start of a program for nolibc, the C library of the programs. [patches/nolibc.patch](patches/nolibc.patch) makes nolibc include it.

## Building and Checking

```bash
make -C boot
make -C boot check
```

`make -C boot` assembles the loader into `boot/build/loader.bin`. `make -C boot check` starts the payload from three disks on the machine with 8 MB of RAM, and then gives the loader the disks that it must refuse and `mkdisk.sh` the arguments that it must refuse. `make -C boot check-tang` starts it from four disks on `asc_reftrace_tang`, the machine of the 8 MB build of the Tang Nano 20K, whose RP2040 reaches only the first 192 KB of RAM. Each start must give the RP2040 no disk command that it refuses: the bridge counts every refusal as an error in its `stat`. Both targets print one line for every case that has passed and stop at the first one that has failed.

## Disk

```bash
sh boot/mkdisk.sh kernel_binary load_address entry_address command_line disk_image [disk_kb]
```

The kernel is a file of the bytes that go into RAM as they are, as `llvm-objcopy -O binary` makes it from a linked kernel. The load address is where its first byte goes, and the entry is the address of its first instruction. Both are physical addresses, from `0x1000` on: with paging off, an address below `0x80000000` is a physical address, and a kernel without an MMU is linked to run there. The command line is one argument of at most 2031 bytes, and it may be empty.

| Sector | Contents |
| --- | --- |
| 0 | 1 KB of zeros; at the byte `0x400` the header, four words with the low byte first: the magic number `0x4b4d4c41` (the bytes `ALMK`), the load address, the size of the kernel in bytes, the entry; at `0x410` the command line and a zero byte |
| 1 and on | the kernel, with zeros up to the end of its last sector |
| after the kernel | left for a file system |

A sector is 4096 bytes. The first sector after the kernel has the number 1 + (size + 4095) / 4096, where the size is the one in the header. The loader reads the last sector of the kernel whole, so `mkdisk.sh` refuses a kernel whose last sector does not end in the 8 MB of RAM, and it refuses a disk image that is the kernel; it writes the disk as `disk_image.part` and renames it when it is whole. With `disk_kb` the disk gets that many KB in all, and the sectors after the kernel are full of zeros; without it the disk ends with the kernel.

The disk of the payload is made and started by hand in this way, after the loader, `asc_reftrace_8m` and the payload are built:

```bash
make -C boot all reftrace build/payload.bin
sh boot/mkdisk.sh boot/build/payload.bin 0x00001000 0x00001008 "console=tty0" boot/build/hand.img
../asc2-tools/reftrace/asc_reftrace_8m -q -d boot/build/hand.img -o boot/build/hand.out boot/build/loader.bin
cat boot/build/hand.out
```

## How the Kernel Starts

The loader has the bridge copy the sector 0 into the page 0 of RAM and checks the header. Then the bridge copies every sector of the kernel to its place, or, for a place past the first 192 KB of RAM, which it reaches on every machine, into the page at `0x1000`, from where the loader copies it. The loader checks each sector at its place by its sum, which the bridge compares with the sum of the sector, and reads and copies it again while the two differ. The loader then prints `loader: starting the kernel` and jumps to the entry. RAM is then:

| Physical address | Contents |
| --- | --- |
| `0x00000000` | the vector table, 1 KB, which the kernel fills |
| `0x00000400` | the header of the disk |
| `0x00000410` | the command line |
| `0x00000c00` | the stack of the loader, up to the end of the page |
| `0x00001000` | the kernel, at its load address, here or above |

The kernel starts with:

* the CPU in kernel mode, with interrupts off, paging off, and `cr0` as a reset has left it;
* `r0`: the amount of RAM in bytes, from the register of the bridge;
* `r1`: the physical address of the command line, `0x410`;
* no device that requests an interrupt, and the disk at rest.

The stack pointer is the loader's, and the kernel sets its own. The variables of the kernel that have no starting value are not in its file, and the loader does not set them to zero: the kernel does. The header and the command line stay in the page 0 for as long as the kernel leaves them there, and the size in the header tells where the sectors of the file system start.

When there is nothing to start, the loader prints the reason and parks the CPU with a number in `r0`:

| `r0` | Line on the console | Reason |
| --- | --- | --- |
| 1 | `loader: the disk cannot be read` | there is no disk, or it has no sector 0 |
| 2 | `loader: no kernel on the disk` | the magic number is another one, the load address is below `0x1000`, or the entry is outside the kernel |
| 3 | `loader: the kernel cannot be read into RAM` | the disk ends before the kernel does, or the kernel does not fit in the RAM of this machine |

## Kernel

```bash
make
make check
make boot-check
make early-check
make drivers-check
make mmu-check
make mmu-boot-check
```

`make` unpacks the kernel's archive, `linux-6.18.65.tar.xz`, from kernel.org into `build/dist`, or from the directory that `DIST` names, and checks its SHA-256. It applies the patches, copies `linux/` into the tree, configures the kernel with `alm_nommu_defconfig` and builds `build/kernel/arch/alm/boot/Image`, the file for `boot/mkdisk.sh`, with the clang and `ld.lld` of `../asc2-llvm/build/bin`; `make LLVM=directory/` names another directory. The programs that Kbuild runs on the host are built with `gcc`, since that clang compiles for Alm only. `make tree` stops when the tree in `build/linux-6.18.65` is ready. The tree is made again from the archive when a patch or a file of `linux/` is added or deleted, since a tree that is only patched or copied over would keep the old file; `build/sources.list` holds the names it was made from.

`make TOOLCHAIN=gcc` compiles the same kernels with the `alm-elf-gcc` of `../asc2-gcc/build/install/bin` and links them with the `ld.lld` and the binary tools of LLVM, into `build/gcc/kernel`, `build/gcc/kernel-init`, `build/gcc/kernel-drivers` and `build/gcc/kernel-mmu`. That GCC assembles with the assembler inside clang, which the kernel's `scripts/as-version.sh` accepts by [patches/gcc.patch](patches/gcc.patch). `make ktools` prints the variables that choose the kernel's tools, for a build that runs Kbuild itself, such as `../asc2-gcc/test/os/run.sh`.

`make check` needs no compiler for the kernel. It assembles `head.S` and `entry.S` of the port with `asa`, links them with [test/entry/harness.c](test/entry/harness.c), which TinyCC builds in the place of the kernel's C, and runs the image on the emulator: the start from the loader, a system call, exceptions in a program and in the kernel, a timer interrupt, a new task and a switch between tasks. It prints `entry test: 40 checks passed, 0 FAILED`.

The same target then runs `make standin-check`, the test of the four drivers that needs no compiler for the kernel either. TinyCC builds the drivers as they are, with every header of the kernel that they name replaced by [test/drivers/standin/kernel.h](test/drivers/standin/kernel.h); only `asm/machine.h` is the port's own. [kernel.c](test/drivers/standin/kernel.c) there keeps as much of the kernel's side of each interface as carries a driver's calls to its device and back, and [checks.c](test/drivers/standin/checks.c) calls the drivers as the kernel does, on the emulator of the Tang Nano 20K, whose disk reaches only the RAM below `RP_DMA_SIZE`, with a typed line and a disk of 13 sectors: the mask of the interrupt controller after each step, the length of a tick on the bridge's clock, a line of the kernel and a line of a program on the console, the typed line, sectors written, read back and refused, with the console and the disk on their shared line, and sectors written from and read to a page above `RP_DMA_SIZE` through the disk's page. The console must be [test/drivers/standin/checks.expect](test/drivers/standin/checks.expect), and the target prints `drivers stand-in test: 45 checks passed, 0 FAILED`. The test shows that the drivers drive the devices as the machine needs; that they fit the kernel is for `make drivers-check` to show.

`make boot-check` builds the kernel a second time in `build/kernel-init`, with the initramfs of [test/init/initramfs.list](test/init/initramfs.list) in it, puts it on a disk, and starts it with the loader on the machine with 8 MB of RAM. The run ends when `/init` prints `init: hello from user mode` through `/dev/kmsg`; the target prints the console and the number of instructions up to that line. `make init-image` builds that kernel and does not start it.

`make early-check` starts the same kernel from the same kind of disk and ends the run at the kernel's line `Run /init as init process`, before `/init` runs. The lines up to there come from the early console of [early_printk.c](linux/arch/alm/kernel/early_printk.c) and from the driver of the console that takes its place on the same data register. The early console must print `printk: legacy bootconsole [early0] enabled` before the driver's `printk: legacy console [ttyS0] enabled`: a driver that starts with no early console prints the whole log again and still reaches `/init`. The target prints the console, the number of lines before the driver, and the number of instructions from the loader's first one to the line of `/init`, which must be a number. The disk and the console are written in a scratch directory under `build/tmp`, removed on every exit.

`make drivers-check` builds a third kernel in `build/kernel-drivers`, with the initramfs of [test/drivers/initramfs.list](test/drivers/initramfs.list), and starts it from a disk of 8 MB. Its `/init`, [test/drivers/init.s](test/drivers/init.s), prints a prompt and reads the line that the runner types there, counts the ticks of a sleep of one second, writes the last sector of the disk, has the kernel forget what it holds of the disk, and reads the sector back. The run ends at the last line of the program. The target compares the lines of the program and of the disk's driver on the console with [test/drivers/drivers.expect](test/drivers/drivers.expect), and the disk after the run with what the program wrote and with the disk before the run; it prints the number of instructions of the run. `make drivers-image` builds that kernel and does not start it.

`make mmu-check` needs no compiler for the kernel either. TinyCC builds the four C files of [linux/arch/alm/mm/](linux/arch/alm/mm/) as they are, with [test/mmu/kernel.h](test/mmu/kernel.h) in the place of the kernel's headers and [test/mmu/kernel.c](test/mmu/kernel.c) in the place of the rest of the kernel, and `asa` assembles `head.S`, `entry.S` and `mm/uaccess.S`. The image runs on the machine with 8 MB of RAM with paging on, and [test/mmu/checks.c](test/mmu/checks.c) checks the layout of the addresses, the page tables, the faults and the copies to and from a program. It prints `mmu test: 70 checks passed, 0 FAILED`.

`make mmu-boot-check` builds the kernel with the MMU, `alm_defconfig`, in `build/kernel-mmu`, with the initramfs of [test/mmu/init/initramfs.list](test/mmu/init/initramfs.list) in it, and starts it from a disk as `boot-check` does. Its `/init` is [test/mmu/init/init.c](test/mmu/init/init.c), which TinyCC builds as a static ELF file linked for `0x00400000`. It makes a hundred children that each write their copy of a page, grows its heap and its stack by 2 MB, maps and unmaps a file, has children take SIGSEGV at the address 0 and on a write to their code, and halts the machine. The run ends when the kernel prints `reboot: System halted`; the lines of the program must be [test/mmu/init/init.expect](test/mmu/init/init.expect), the kernel must have reported no bad page and no fault of its own, and the target prints the number of instructions. `make mmu-image` builds that kernel and does not start it, and `make mmu-init` builds the program alone.

## Port

The port has two configurations. With `alm_nommu_defconfig` the kernel runs with paging off and has no MMU (`CONFIG_MMU` is off), so an address of the kernel and of a program is a physical address. With `alm_defconfig` it runs with paging on; [Kernel With the MMU](#kernel-with-the-mmu) tells what differs. The list below is the kernel without the MMU.

* Memory: the kernel is linked for `0x30000` (`RP_DMA_SIZE`), and its first word is its first instruction. The page 0 stays the CPU's, with the vector table, and `setup.c` keeps one page below `0x30000` for the disk, which reaches no RAM above it, and gives out no other page there: on the Tang Nano 20K that RAM is the bridge's, which the CPU reaches slowly over the link, and the rest is the SDRAM. The RAM above the kernel, up to the amount that the loader has named in `r0`, is the kernel's to give out. The registers of the bridge are reached through the kernel's window, at `0x80ff0000`, with `RP_REG()` of [machine.h](linux/arch/alm/include/asm/machine.h), which has the numbers of the machine under the names of `asc.h`.
* The start, [head.S](linux/arch/alm/kernel/head.S): copies the command line into the kernel, clears the variables without a value, fills the vector table and calls `start_kernel`.
* Traps, [entry.S](linux/arch/alm/kernel/entry.S): an exception, an interrupt and `int` each save the registers and the trap record of `cr1`, `cr2`, `cr4` and `cr5` on the kernel stack as a `struct pt_regs`, clear T, and call `do_exception`, `do_int` or `do_irq` with the address of the frame. The work before and after a handler is the kernel's common entry code (`GENERIC_ENTRY`).
* The system call: `int 0x80` with the number in `r7`, the arguments in `r0` to `r5` and the result in `r0`. The numbers are those of `asm-generic/unistd.h`. `int 3` is a breakpoint.
* Signals, [signal.c](linux/arch/alm/kernel/signal.c): the handler finds its three arguments on the stack of the program, as C expects them, and returns through `lr` to two instructions on the same stack that call `rt_sigreturn`.
* The AI accelerator, [array.c](linux/arch/alm/kernel/array.c): a program gets `w0` to `w2` and `x0` to `x2` on its first instruction on the accelerator. A program starts with A of `cr0` clear, so that instruction raises the privileged instruction exception; `do_exception` enters as for any exception of a program, marks the task, loads zeros into the six registers and returns to the instruction. The return to user mode in `entry.S` sets A for a marked task, and the switch saves the six registers of a marked task and loads those of the next one. The frame of a signal holds the mark and the registers after the ucontext, as the frame of x86 holds its FPU, and `rt_sigreturn` puts them back. A child of `fork` gets the mark and the registers of its parent; `exec` clears both.
* Programs are files in the flat format (`CONFIG_BINFMT_FLAT`). A program starts in user mode with interrupts on, every register zero, and `sp` at the number of its arguments, which their addresses and the addresses of the environment follow. A new thread or a child of `vfork` gets the stack that `clone` names, or keeps the parent's.
* Devices: the port has a console for the first messages, [early_printk.c](linux/arch/alm/kernel/early_printk.c), which the kernel drops when a driver registers the real one, and reads the clock of the bridge for short delays. The driver of the interrupt controller defines `alm_pic_init()`, which `init_IRQ` calls, and names its handler with `set_handle_irq()`; every vector from 8 on enters it through `do_irq`, with the vector in `regs_vector()`. The driver of the timer defines `alm_pit_init()`, which `time_init` calls. `inb()` and `outb()` are the port instructions.

## Drivers

Four drivers in [linux/drivers/](linux/drivers/) serve the devices: two of the chip, and two of the bridge, the microcontroller beside the chip. [patches/drivers.patch](patches/drivers.patch) adds them to the kernel's configuration, each on unless it is turned off. The first comment of each file describes its device.

* The interrupt controller, [irq-alm-pic.c](linux/drivers/irqchip/irq-alm-pic.c), `CONFIG_ALM_PIC`: eight lines, at the vectors 8 to 15. The controller remembers a request of the timer, line 0, or of the keyboard, line 1, and forgets it when the CPU takes it. The line of the bridge, line 2, is a level, and the kernel keeps it masked while its handlers run. A driver gets the kernel's number for a line with `irq_create_mapping(NULL, line)`.
* The timer, [timer-alm-pit.c](linux/drivers/clocksource/timer-alm-pit.c), `CONFIG_ALM_PIT`: the tick. The kernel counts time in ticks, `HZ` of them to a second, and reads no clock besides. A tick is `PIT_PERIOD` steps of the timer, 32768, which are as many instructions on the emulator. A second of the kernel is `HZ` such ticks and so much longer than a second of the bridge's clock; the first comment of the file tells why.
* The console, [alm_console.c](linux/drivers/tty/alm_console.c), `CONFIG_ALM_CONSOLE`: the console of the kernel's messages, which takes over from the console of the first messages, and the terminal `ttyS0`, which `/dev/console` opens. The kernel picks it by itself, and `console=ttyS0` on the command line names it. Typed bytes come with the interrupt of the bridge while the terminal is open, and wait in the bridge at other times.
* The disk, [alm_disk.c](linux/drivers/block/alm_disk.c), `CONFIG_BLK_DEV_ALM`: the block device `almda`, with blocks of 4 KB, the size of the disk's sectors. The driver finds the size of the disk by reading and prints it, as in `almda: 2048 sectors of 4096 bytes`. The device is the whole disk, from the sector 0 with the header of the loader on. The kernel looks for a partition table in the sector 0, where the disk of `mkdisk.sh` has zeros. A machine without a disk has no `almda`. The bridge copies each sector between the disk and the page of the request by itself when the page lies below `0x30000`, all that the bridge of the Tang Nano 20K reaches of its 8 MB; a sector whose page lies above goes through the disk's page of `setup.c`, and the CPU copies it between the two pages.

The console and the disk share the line of the bridge. Each of the two handlers finds out from the registers of the bridge whether a request is its own, and each driver keeps its own bit of the interrupt enable register.

## Kernel With the MMU

* Addresses: a page is 4 KB, and a program's page tables have two levels of 1024 entries, with the top table at `cr3`. A program has the addresses below `0x70000000` (`TASK_SIZE`). The kernel runs in its window at `0x80000000` (`PAGE_OFFSET`), which the CPU translates without the tables: the physical address is the address less `0x80000000`. The kernel is linked for `0x80030000` and still loaded at `0x30000`; `head.S` jumps into the window before it calls C. The addresses from `0x70000000` to `0x80000000` are translated and are the kernel's; `vmalloc` has the first 16 MB of them, in the tables of every program.
* Page tables, [pgtable.h](linux/arch/alm/include/asm/pgtable.h): the CPU reads the bits 0 to 2 of an entry, present, writable and user, and the bits 3 to 11 are the kernel's. The CPU sets no accessed and no dirty bit, so the kernel keeps both itself: a page that is not young is mapped as not present, and a page that is not dirty as read-only, and the fault that follows sets the bit. The machine has no bit that forbids execution, so a program may run every page that it may read, and any right that `mmap()` gives includes reading and running.
* Faults, [fault.c](linux/arch/alm/mm/fault.c): the address is in `cr2` and the cause in `cr5`. A fault in a program that no mapping allows ends with SIGSEGV; one of the kernel on a program's address, in a place that the exception table names, makes the copy return `-EFAULT`.
* The TLB, [tlbflush.h](linux/arch/alm/include/asm/tlbflush.h): a write to `cr3` empties it, and that is the only flush of the TLB that the machine has.
* The cache of instructions, [cacheflush.h](linux/arch/alm/include/asm/cacheflush.h): the chip keeps the instructions that it has fetched, does not notice a write to memory, and empties the cache on every interrupt and exception, on `int` and `iret`, and on a write to a control register. A program runs its first instruction after an `iret`, so the pages of a program need no flush; code that the kernel writes and then runs itself with no trap between is flushed by `flush_icache_range()`, which writes `cr6`. The chip has no cache of data.
* Copies to and from a program, [uaccess.S](linux/arch/alm/mm/uaccess.S): each instruction that may fault has an entry in the exception table with the address where the copy goes on.
* Programs are ELF files (`CONFIG_BINFMT_ELF`), linked for `0x00400000`. `fork` copies the address space, with the pages shared until one side writes.
* The system calls of Alm, [sys_alm.c](linux/arch/alm/kernel/sys_alm.c): `set_thread_area` (244) and `get_thread_area` (245) keep the thread pointer of a task, which `clone` with `CLONE_SETTLS` sets for a new one, and `atomic_cmpxchg_32` (246) swaps a word of a program if it holds the expected value, since the CPU has no instruction that does it.

## Finding Where a Kernel Stops

A kernel that is being brought up stops in three ways: with a double fault, in a loop, or parked. The runner tells the address and the trap record of a double fault. The way there is in the addresses of the last 4096 instructions, which the runner writes with `-l`, each with its symbol if `-y` names the map of the kernel:

```bash
llvm-nm -n vmlinux > vmlinux.map
../asc2-tools/reftrace/asc_reftrace_8m -q -n 500000000 -d disk.img -o console.txt -l last.txt -y vmlinux.map boot/build/loader.bin
tail last.txt
```

A line of `last.txt` reads `1203417 00002a5c start_kernel+0x1c`: the number of the instruction, its address, and its place in a function. The file is written however the run has ended, so the limit of `-n` shows the loop that a kernel turns in.

## Debugging the Kernel With kgdb

[kgdb.c](linux/arch/alm/kernel/kgdb.c) is the kernel's end of GDB's remote protocol, on the console through `kgdboc`. [test/kgdb/build.sh](test/kgdb/build.sh) builds a kernel with it, from `alm_defconfig` and [kgdb.config](linux/arch/alm/configs/kgdb.config), and a boot disk whose command line has `kgdboc=ttyS0,115200 kgdbwait`, so the kernel stops early in its start and waits for GDB:

```bash
sh test/kgdb/build.sh CC=clang
sh test/kgdb/run.sh
```

`run.sh` boots that kernel in `asc_gdb_8m -r -c 0`: the machine runs from reset with no debugger on the emulator's own server, and its console is on a free TCP port, which waits for a client before the machine starts. [test/kgdb/proxy.py](test/kgdb/proxy.py) is the client: it logs the console, and once kgdb waits it starts `alm-elf-gdb vmlinux` with the scripts of [test/kgdb/](test/kgdb/) and passes the bytes between GDB and the console. The scripts stop at `kgdbwait` and at a `sysrq` stop, step one instruction of each kind through `kgdb_steps` ([kgdb-steps.S](linux/arch/alm/kernel/kgdb-steps.S)), step over the save of the interrupt flag in `kgdb_irqs` and take an interrupt after its restore, have a breakpoint and a step refused, stop at `sys_openat` with a backtrace into the trap frame of `handle_int`, step a load of `__copy_user` that takes a page fault, write the registers at the stop, and detach; the boot then goes on to the shell's prompt, and a program's `int 3` and invalid word end it with SIGTRAP and SIGILL.

What kgdb does on Alm, and where it stops:

* Registers: `g` and `G` carry r0-r7, fp, sp, lr, ip and flags of the trap frame. `p` also reads the control registers, `cr1` and `cr5` as the trap saved them and the others as they are now, and `ksp` as the address just above the frame; the registers of the AI accelerator read as unavailable. At a trap in kernel mode sp is the frame's own place, which the frame does not hold, so a write of sp there is ignored and `p $sp` reads the old value back. A write of flags changes only the arithmetic flags.
* Breakpoints are the word `0x000000ff`, an invalid instruction, written into the kernel's text. kgdb reads and writes the text itself, not through the copy routines, so a breakpoint may be in [uaccess.S](linux/arch/alm/mm/uaccess.S). It refuses one in the code from the entry of a trap to the save of its frame (`handle_exception`, `handle_int`, `handle_irq`) and from the restore of a frame to its `iret` (`restore_all_t`): a trap there would overwrite the frame of the first.
* Steps: the CPU has no trap flag, so kgdb steps in software. It works out where the instruction goes, plants a breakpoint there, and lets the CPU run with interrupts off until it stops; the stop gets the interrupt flag that the code has there, or the one from before the instruction when a breakpoint on the instruction itself stops it first. It refuses a step over `iret` and `hlt`, a step into the ranges above, and a write to ip that it does not work out, all with `E22`. A call or a jump to itself is done in the frame, and so is `mov flags`, which would read the interrupt flag that the step clears and make `arch_local_irq_restore()` leave interrupts off. A step over a load that faults takes the fault, and the stop comes after the load has run again.
* One CPU; no hardware breakpoints and no watchpoints.

On the board the console goes through the bridge, which takes Ctrl-A for its monitor and turns a carriage return into a line feed. Its raw mode passes every byte unchanged until the host closes the serial port, and `bridge.py raw` switches it on and joins the port with GDB ([../asc2-bridge/](../asc2-bridge/)):

```bash
alm-elf-gdb test/kgdb/build/clang/vmlinux -ex 'target remote | python3 -I ../asc2-bridge/host/bridge.py raw'
```

The same disk boots the board from the flash of the RP2350-Tiny, which holds 920 sectors of 4 KB for it. `kgdb.config` leaves out kallsyms, since GDB reads the symbols from `vmlinux`, and the drivers of the keyboard, the mouse and HID devices, which the terminal of kgdboc would bring in; `build.sh` prints the number of sectors of the disk and refuses one of more than 920. [test/kgdb/board.md](test/kgdb/board.md) is the session on the board, step by step, with what each step prints.

## Typing at the Prompt

A session of typed lines is a file that the runner gives the console with `-i`. A kernel that takes all of it at once shows the lines where it read them and not where a person would have typed them. With `-p` and the text of the prompt the runner types a line each time the prompt has appeared:

```bash
../asc2-tools/reftrace/asc_reftrace_8m -q -n 500000000 -d disk.img -i session.in -p '# ' -o console.txt boot/build/loader.bin
```

[../asc2-tools/Readme.md](../asc2-tools/Readme.md) describes the runner and its other options.

## Programs

```bash
make -C user
make -C user check
```

`make -C user` builds the programs into `user/build/` and writes `user/build/initramfs.list`, which names them for the kernel's `gen_init_cpio`; a kernel built with that path as its `CONFIG_INITRAMFS_SOURCE` holds the file system in its image. The build needs the clang and `ld.lld` of `asc2-llvm` and the kernel's tree, for nolibc and the kernel's headers. `make -C user check` needs no compiler for Alm: it builds the programs for the computer it runs on, which must run Linux, types [user/test/session.in](user/test/session.in) into the shell, and compares what is printed with [user/test/session.expect](user/test/session.expect); then it packs the list with `gen_init_cpio` and compares the names in the archive with [user/test/initramfs.expect](user/test/initramfs.expect).

`make linux-suite` in [../asc2-tests/](../asc2-tests/) boots a kernel with these programs to the shell and types a session there; [../asc2-tests/Readme.md](../asc2-tests/Readme.md) tells what it checks.

| File | Program |
| --- | --- |
| `/init` | the process 1: mounts `/proc` and `/dev`, starts the shell, takes the status of every process that ends, and halts the machine when the shell ends |
| `/bin/sh` | the shell |
| `/bin/hello` | prints `hello, world` and each of its arguments on a line |
| `/bin/sleep` | waits for the number of seconds that it is given |
| `/bin/badaddr` | hands the kernel an address outside the memory and prints what the kernel answered |
| `/bin/restart` | sleeps for a second while a child stops and continues it, and checks that the sleep went on to its first end and kept the number of its system call in `r7` |

The first file system has, beside the programs, `/dev/console`, which the kernel opens for `/init`, and the empty directories `/proc` and `/mnt`.

The shell prints `# ` and reads a line of at most 255 bytes. It splits the line into at most 32 words at the blanks; it has no quotes, no variables and no pipes. The first word is a command of the shell or a program:

| Command | What it does |
| --- | --- |
| `echo word...` | prints the words with one blank between them |
| `ls [path...]` | prints the names in each directory, one on a line, a directory with `/` after its name; without a path, those of the current directory |
| `cat [file...]` | prints the files; without a file, the input up to its end |
| `mount` | prints the mounted file systems, from `/proc/mounts` |
| `mount -t type device directory` | mounts a file system |
| `exit [status]` | ends the shell, with the status of the last command if none is given |
| any other word | runs the program of that path, or the program of that name in `/bin` if the word has no `/`, with the words as its arguments, and waits for it |

The messages of the shell give an error of the kernel as nolibc prints it, by its number: `cat: nothing: errno=2`.

A kernel without an MMU cannot copy the memory of a process, so it has no `fork()`. The shell and `init` start a program with `vfork()` and `execve()`: the child runs in the memory of its parent, on the parent's stack, while the parent sleeps, until the child becomes another program or ends. A child that returned from a function would leave its parent to return through a frame that the child has since written over, so `arch-alm.h` has the compiler expand `vfork()` in the function that calls it.

### What a Program Finds When It Starts

The kernel starts a program in user mode at `_start`. `sp` holds the address of `argc`; after `argc` come the pointers of `argv`, a zero word, the pointers of `envp`, and a zero word. No auxiliary vector follows: the flat format has none.

`_start` of `arch-alm.h` sets `fp` to 0, pushes the address of `argc`, and calls `_start_c()` of nolibc, which calls `main()` and then `exit()`.

A system call is `int 0x80`, the vector of Linux on x86, with the registers of the EABI of ARM: the number in `r7`, the arguments in `r0` to `r5`, and the result in `r0`, where a number from -4095 to -1 is an error. The programs count on the kernel to keep every other register. The numbers are those of the kernel's `scripts/syscall.tbl` for a 32-bit machine.

A stack does not grow without an MMU: a program has the stack that its file asks for, 8192 bytes for the programs of `user/`.

### Root With the MMU

```bash
make -C rootfs
```

The kernel with the MMU runs BusyBox 1.38.0, linked statically with the musl of [../asc2-musl/](../asc2-musl/) at `0x00400000`: the shell `ash`, the usual tools on files and text, `init`, `mount`, `ps`, `free`, `dmesg` and `vi`, and nothing of the network. `make -C rootfs` checks the release's archive by its SHA-256 and by the signature of its maintainer against [rootfs/busybox.pub](rootfs/busybox.pub) with GnuPG's `gpg` and `gpgv`, configures it from [user/busybox.config](user/busybox.config), which lists the options that differ from `make allnoconfig`, runs `make` in `asc2-musl`, which builds musl when it is missing or older than its sources, and builds BusyBox with the clang of `asc2-llvm`. The root in `rootfs/build/root` is BusyBox with a link for each of its programs, the files of [rootfs/etc/](rootfs/etc/) and `/init`, a link to BusyBox, which runs as `init`: [rootfs/etc/inittab](rootfs/etc/inittab) runs [rootfs/etc/init.d/rcS](rootfs/etc/init.d/rcS), which mounts `/proc`, `/sys`, `/dev` and the disk's first partition on `/mnt`, and then a shell on the console. `/tmp` is a directory of the root, which is in RAM already: the kernel has no `CONFIG_TMPFS` and refuses a mount of tmpfs. The same root is `rootfs/build/initramfs.list`, for `CONFIG_INITRAMFS_SOURCE`, and `rootfs/build/rootfs.ext2`, an ext2 file system that `fakeroot` and the `mke2fs` of e2fsprogs make and that [rootfs/mkpart.sh](rootfs/mkpart.sh) puts on a disk of `boot/mkdisk.sh` as its first partition, `/dev/almda1`.

```bash
make busybox-disk
../asc2-tools/reftrace/asc_reftrace_8m -q -u "# " -d build/busybox.img -o console.txt boot/build/loader.bin
```

`make busybox-disk` builds this root, the kernel with the MMU and the root in it as its initramfs, in `build/kernel-busybox`, and the disk `build/busybox.img` that the loader starts: the kernel, which boots quietly, and the ext2 image as the first partition, which the system mounts on `/mnt`. The machine with 8 MB of RAM boots it to the prompt of the shell in 53 million instructions.

A computer with no tool for ext2 brings a program to this system behind the partition. `dd` fills the program with zeros to whole sectors of 4096 bytes, `cat` puts it after a copy of the disk, and [rootfs/bin/take](rootfs/bin/take) of the system copies everything behind the partition into a file and marks it as a program:

```bash
dd if=hello of=hello.sectors bs=4096 conv=sync
cat build/busybox.img hello.sectors > disk.img
```

```
# take hello
# ./hello
```

`make linux-mmu-suite` in [../asc2-tests/](../asc2-tests/) boots the kernel with the MMU and this root and types two sessions there, with a reboot between them. The first runs `/mnt/process`, a program of musl that the suite puts on the disk, which checks `fork`, the growth of the heap and the stack, and the signal of a load from a bad address. `/mnt/array` checks that the registers of the AI accelerator are each process's own: two processes that hand a byte to each other a hundred times each check their registers on every turn, a program reads its own registers after a signal handler has written them, a child of `fork` reads its parent's, and a program that `exec` starts reads zeros. `/mnt/digits`, the recognizer of [../asc2-nn/](../asc2-nn/) in its array form, recognizes the 20 test pictures.

`make chip-linux-8m` and `make chip-linux-mmu-8m` in [../asc2-tests/](../asc2-tests/) boot the two kernels on the simulated chip behind 8 MB of RAM, each instruction compared with the emulator, and count the boot to the shell's first prompt. The seconds are those of the bus at the 110000 requests a second of an RP2040:

| Kernel | Boot on the simulated chip |
| --- | --- |
| Without the MMU | 12.6 million transactions on the bus, 114 s |
| With the MMU | 48.9 million instructions and 36.2 million transactions, 329 s |

## Flat Format

```bash
make -C tools/elf2flt
make -C tools/elf2flt check
tools/elf2flt/alm-elf2flt [-s stack_size] path_to_program output_file
```

A program is linked to run at the address 0 and runs wherever the kernel has found memory for it. Its file is in the flat format (bFLT, version 4): the text, the data, and the relocations, the list of the places in the program that hold an address of the program. When the kernel has loaded the file, it adds to the address in each place the address where the text or the data went.

`alm-elf2flt` makes the file from an ELF file that `ld.lld` has linked with [user/flat.ld](user/flat.ld) and with `--emit-relocs`, which keeps the relocations of the object files in the linked program. The script lays the program out as the format counts its addresses:

| Address | Contents |
| --- | --- |
| 0 | four free bytes: the kernel leaves an address of 0 as it is, so nothing may have it |
| 4 | the text and the constants |
| a multiple of 32 after them | the data |
| after the data | the variables without a starting value, for which the file has no bytes |

The file:

| Offset | Contents |
| --- | --- |
| 0 | the header, 64 bytes: `bFLT`, the version 4, then the offsets in the file of the first instruction, of the data, of the end of the data and of the end of the variables without a value, the size of the stack, the offset and the number of the relocations, and the flags, which are 1: the kernel reads the whole file into RAM |
| 64 | the text, the address 0 of the program |
| `data_start` | the data |
| `data_end` | the relocations, a word each |

The numbers of the header and the relocations have the high byte first, as in the flat file of every machine. A relocation is the address in the program of one place. An address in the place below the size of the text is moved with the text, and one from there on with the data. A place is one of two kinds:

| Place | In the file | Relocation |
| --- | --- | --- |
| a 32-bit word, such as a pointer in the data | the address with its high byte first; the kernel writes it back with the low byte first | the address of the word |
| `li` and after it `lih` of the same register, as the code loads an address | the two instructions as the linker left them, with the lower half of the address in `li` and the upper half in `lih` | the address of the `li`, with the bit `0x80000000` |

A jump or a `call` holds a distance in the text, which is the same wherever the text goes, and has no relocation. [linux/arch/alm/include/asm/flat.h](linux/arch/alm/include/asm/flat.h) defines the bit of a pair, and how the kernel reads and writes a place.

`alm-elf2flt` refuses a program that the kernel would relocate wrongly, names the place, and writes no file: a `lih` that does not follow its `li`, a place that holds the address 0, a word that differs from what its relocation gives, a section at the address 0 or out of its order, and a program linked without `--emit-relocs`. The size of the stack is 4096 bytes unless `-s` gives another.

`make -C tools/elf2flt check` writes a program with one place of every kind as an ELF file ([tools/elf2flt/test/prog.h](tools/elf2flt/test/prog.h)), turns it into a flat file, and reads the file back: every word of the header, the text, the data, and the relocations. Then it loads the file at two addresses as `fs/binfmt_flat.c` does, with the functions of `asm/flat.h` compiled for the computer it runs on, and compares every byte in memory with the program moved by hand. Then it gives `alm-elf2flt` five programs that it must refuse. These parts need only the C compiler of this computer.

Last, the check links [tools/elf2flt/test/longcall.s](tools/elf2flt/test/longcall.s) with `ld.lld` and `--emit-relocs`, as the programs of `user/` are linked. Its call does not reach its function, so the linker puts a thunk between them, `__AlmLongThunk_far`, whose `li` and `lih` hold the function's address. The flat file must have the thunk's pair among its relocations, or the thunk jumps to the linked address of the function after the kernel moves the program. This part needs the Alm clang and `llvm-nm` in `../asc2-llvm/build/bin`, which `make` in `../asc2-llvm` builds. Its two files go in a scratch directory under `tools/elf2flt/build/tmp`, removed when it ends. It prints `passed: longcall (the thunk at 0x00000004 is relocated)`.

## License

The kernel is under the GNU General Public License, version 2, whose text is [GPL-2.0](GPL-2.0). The headers that programs include are under it with the exception in [Linux-syscall-note](Linux-syscall-note), which lets a program call the kernel without falling under the GPL. Both files are copies of `LICENSES/` of the kernel's release. The files of [linux/](linux/) and the patches are under the same terms, and a source file names its license in its first line, as the kernel's files do; `arch-alm.h` keeps nolibc's LGPL-2.1 or MIT. The rest of the directory, the loader, the tools, the programs and the tests, is under the license of the platform, the GNU General Public License, version 2.
