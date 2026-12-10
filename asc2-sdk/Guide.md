Programming With the ASC2 SDK
============================

## Open a Terminal

Download the archive for your computer from the [SDK releases](https://github.com/toksaitov/asc2-project/releases/latest). Extract the whole `asc2-sdk` folder wherever you keep your tools. You can move it later.

Open a terminal in that folder. Run the command for your shell. It adds the tools to this terminal's search path.

| Shell | Command |
| --- | --- |
| Linux or macOS, including Bash and Zsh | `. ./env.sh` |
| Windows Command Prompt | `env.cmd` |
| Windows PowerShell | `.\env.ps1` |

For every terminal to find the tools, add the full path of the SDK's `bin` folder to your user `PATH` and open a new terminal.

## Compile and Run a Program

Copy `examples/bare/hello.c` into a folder for your work. Open that folder in the same terminal. The program writes to the console of an Almurut II and divides two 64-bit integers. Build it with Clang and run it in the emulator.

```sh
alm-clang -g -o hello.elf hello.c
asc --console hello.elf
```

```text
Hello from C!
1000000000000 / 7 = 142857142857
```

The ELF file contains the program and its debug symbols. To run it through the chip's logic in the simulator, type `asc_sim hello.elf`. To see the emulator's screen and registers, type `asc hello.elf`. Press Ctrl+C to leave the screen.

GCC and TinyCC can build the same source. Choose either command to replace the Clang command above.

```sh
alm-elf-gcc -g -o hello.elf hello.c
alm-tcc -o hello.elf hello.c
```

For assembly, copy `examples/bare/hello.s` into your work folder. Type `asa hello.s hello.bin` and then `asc hello.bin`. The machine starts with 192 KB of RAM. For a program that needs 8 MB, type `asc --ram 8M hello.bin`.

## Boot an Operating System

Each command opens a guest console. Use Ctrl+C to leave. Each boot starts with its own copy of the supplied disk.

| System | Command | Try at the guest prompt |
| --- | --- | --- |
| Rach2 | `asc --boot rach2` | `ls` |
| xv6 | `asc --boot xv6` | `ls` |
| Linux with BusyBox | `asc --boot linux` | `uname -a` |

To keep changes between boots, copy the corresponding disk file from `images` to your work folder. For example, `asc --boot rach2 -d system.img` uses your copy of the Rach2 disk. The Rach2 and Linux programs in `examples` each have a Makefile. Copy either example directory to your work folder and type `make run` in it to build the programs and see their shell session.

## Debug With GDB or LLDB

Build `hello.elf` with Clang and `-g` as above. In one terminal, start the machine and wait for the debugger.

```sh
asc_gdb -g 1234 hello.elf
```

In a second terminal with the SDK on its path, open the same ELF file with `alm-elf-gdb hello.elf`. At the GDB prompt enter these commands.

```text
target remote localhost:1234
break main
continue
print divisor
```

GDB stops on the source line in `main` and prints `$1 = 7`. For LLDB, start a fresh server, open `alm-lldb hello.elf` and enter `gdb-remote localhost:1234`, `breakpoint set -n main`, `continue` and `target variable divisor`.

## Run on a Tang Nano 20K

Use the Tang Nano 20K and a Raspberry Pi Pico bridge. With both USB cables unplugged, connect the boards according to the [Tang pin table](https://github.com/toksaitov/asc2-project/blob/main/asc2-targets/tang-nano-20k/Readme.md#wires). On Linux your account needs access to the Tang programmer and the Pico serial port. On Windows the Tang programmer's USB interface needs WinUSB. If your account lacks USB access, an administrator can set it up once.

1. Connect only the Tang's USB cable. From the SDK folder, type `openFPGALoader -b tangnano20k boards/tang-20k/hardware.fs`. The design stays in the FPGA until the Tang loses power.
2. Hold BOOTSEL while connecting the Pico's USB cable. Copy `boards/bridge/pico.uf2` to the drive that appears. The Pico restarts as a serial device.
3. Type `bridge cmd wires`. Check for the following reply before running a program.

```text
ok wires D0 D1 D2 D3 D4 D5 D6 D7 ACK REQ UIO_OE
```

Return to the folder with `hello.elf` and run the program. The board prints the same two lines as the emulator. Press Ctrl+] to leave the console.

```sh
bridge run hello.elf
```

### Rebuild the FPGA Design

Apio is included on Linux x86-64, Apple silicon and Windows. From a writable SDK folder, fetch its FPGA tools once and build the supplied project. With the Pico unpowered and the Tang connected, upload the result.

```sh
apio packages install
apio build -p boards/tang-20k
apio upload -p boards/tang-20k
```

On Intel macOS and Arm Linux, use the supplied bitstream with `openFPGALoader`. For the 8 MB Tang design use `boards/tang-20k-8m` and the matching `boards/bridge/pico-8m.uf2`. The board Linux disk and loader are in `boards/linux` and use the RP2350-Tiny with `tiny-linux.uf2`. To trace the unpaired Tang design with its 192 KB disk window, use `asc_reftrace --board tang-20k-8m` with your program.

## Tool Reference

| Work | Commands |
| --- | --- |
| Compile C for Alm | `alm-clang`, `alm-elf-gcc`, `alm-tcc` |
| Assemble and link | `asa`, `alm-elf-as`, `alm-ld.lld`, `alm-elf-ld` |
| Inspect objects and libraries | `alm-elf-objdump`, `alm-elf-nm`, `alm-elf-ar`, `alm-llvm-readelf` |
| Run, simulate and trace | `asc`, `asc_sim`, `asc_reftrace`, `qemu-system-alm`, and on Linux `qemu-alm` |
| Debug | `asc_gdb`, `alm-elf-gdb`, `alm-lldb` |
| Build and script | `make` (GNU Make), `asc2-python` (Python 3) |
| Work with boards | `bridge`, `picotool`, `openFPGALoader`, `apio` on the hosts above |
