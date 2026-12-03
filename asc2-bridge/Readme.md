ASC2 Bridge
===========

This directory contains the bridge: the firmware of the microcontroller that stands next to the Almurut II chip of ASC2. The bridge is the chip's link to memory, storage, and every peripheral: it gives the chip the clock and the reset and answers every access that the CPU makes on the bus, with the RAM, the boot ROM, a console, a disk, a clock, a screen, and a button. On the bench it is the RP2040 of a Raspberry Pi Pico or the RP2350 of a Waveshare RP2350-Tiny, on jumper wires to a board with the chip in its FPGA: a DE10-Lite ([../asc2-targets/de10-lite/](../asc2-targets/de10-lite/)) or a Tang Nano 20K ([../asc2-targets/tang-nano-20k/](../asc2-targets/tang-nano-20k/)). On the demo board of Tiny Tapeout (v3.2 or v3.3) it is the RP2350B of the board, and the traces of the board are the wires. The overview of the whole platform is in [../Readme.md](../Readme.md). [../asc2-kb/bus-protocol-v1.md](../asc2-kb/bus-protocol-v1.md) describes the bus, [../asc2-emulated/asc.h](../asc2-emulated/asc.h) defines the memory and the devices, and [../asc2-kb/bridge-design.md](../asc2-kb/bridge-design.md) records why the bridge is built as it is.

## Layout

* [firmware/bridge.c](firmware/bridge.c): the firmware. Core 1 serves the bus and does nothing else ([firmware/server.h](firmware/server.h)); core 0 has the USB serial port with the console and the monitor, the flash work of the disk ([firmware/disk.h](firmware/disk.h)), the keyboard that the bridge plays, and the watchdog. The header comment lists the pins and the commands of the monitor.
* [firmware/paired.h](firmware/paired.h): the 8 MB mode, a bridge beside an FPGA that keeps the chip's RAM above the bridge's own: pairing, the FPGA's own requests, and the copy orders through which core 0 reaches the FPGA's RAM.
* [firmware/pins.h](firmware/pins.h): the pins of the three boards: the Pico and the RP2350-Tiny of the bench, and the demo board.
* [firmware/boards/](firmware/boards/): the board file of the demo board for the Pico SDK.
* [firmware/devices.h](firmware/devices.h): the memory and the devices in plain C: what the bridge answers to a request. The firmware includes it, and so does its test, which runs on the computer that builds the firmware.
* [firmware/console.h](firmware/console.h): what the bridge does with a byte typed on the serial port before it goes to the chip, outside the raw mode of the console and in it.
* [firmware/mem.h](firmware/mem.h): the RAM of the chip behind five functions, which the rest of the firmware calls for every byte of it, and [firmware/mem_array.c](firmware/mem_array.c), the back end that keeps it in an array of the microcontroller's RAM.
* [firmware/mem_psram.c](firmware/mem_psram.c): the back end that keeps the RAM in the PSRAM of an RP2350 board that has one, through the memory window of the chip's QMI.
* [firmware/rpbus.pio](firmware/rpbus.pio): the handshake of one byte, for the PIO of the RP2040 or the RP2350.
* [firmware/test/](firmware/test/): the test of [devices.h](firmware/devices.h) against the emulator, the test of the console in the raw mode, and the test of the pins of the demo board.
* [host/bridge.py](host/bridge.py): a script for the computer on the USB port that loads a program through the monitor and is its terminal, and [host/term_test.py](host/term_test.py) and [host/steps_test.py](host/steps_test.py), its tests on a pseudo-terminal and against a stand-in for the bridge.
* [bench/](bench/): the memory test of the bus, with a firmware and an FPGA design of its own. It checks the wires and the protocol without a CPU. See [bench/Readme.md](bench/Readme.md).

## Building and Loading the Firmware

The build needs the Pico SDK 2.3 or later and the Arm GCC toolchain. The SDK 2.2 adds TinyUSB's vendor driver and its buffers, 716 bytes of RAM, for the Microsoft OS 2.0 descriptor of the reset interface, and the image of an RP2040 no longer fits; the configure step refuses an SDK older than 2.3.

```bash
cd firmware
cmake -S . -B build -DPICO_SDK_PATH=$HOME/pico/pico-sdk
make -C build
```

This makes `build/bridge.uf2`. The build stops on any warning. With `picotool` the file goes onto a Pico that is plugged in, without a press of its button:

```bash
picotool load -f -x build/bridge.uf2
```

Without `picotool`, hold the BOOTSEL button of the Pico while plugging it in and copy the file to the drive that appears. On the demo board the button is called BOOT.

### An RP2350 on the Bench

```bash
cd firmware
cmake -S . -B build-tiny -DPICO_SDK_PATH=$HOME/pico/pico-sdk -DPICO_BOARD=waveshare_rp2350_tiny
make -C build-tiny
```

This builds the firmware for a Waveshare RP2350-Tiny, a small board with an RP2350A, which takes the place of the Pico on the same wires. GP0 to GP15 are the Pico's. The keyboard and the debug port are one pin higher, on GP17 to GP21, since GP16 is the colour LED of the board; the button is on GP22, and the display on GP26 (SDA), GP27 (SCL), GP28 (D/C), and GP29 (RST). With this board the board suite of [../asc2-tests/](../asc2-tests/) passed beside the DE10-Lite and beside the Tang Nano 20K: all 49 checks and about 76 million requests on the bus on each, none broken off and none repeated, with the clock of the chip from the bridge and the delays of the pads of a Tiny Tapeout chip. The RP2350A is of one family with the RP2350B of the demo board, so the bus, the memory, and the devices of that firmware have already run on its kind of microcontroller.

### The Demo Board of Tiny Tapeout

```bash
cd firmware
cmake -S . -B build-tt -DPICO_SDK_PATH=$HOME/pico/pico-sdk -DPICO_BOARD=tt_demoboard_v3 -DTT_DESIGN=N
make -C build-tt
```

`N` is the address of the chip in the multiplexer of its shuttle, which the shuttle's data sheet gives after the closing. This firmware builds without warnings, and `make -C firmware/test` checks each of its pins against the netlists of both versions of the board; its first run is on the first demo board with the chip. What it does differently from the bench:

* It chooses the design at power-up: the pulses of the address, then the enable, with the reset held.
* It releases the reset with the clock stopped, waits 200 us, and then starts the clock. After that its pin of the reset is an input, so the reset button of the board works, and a press of it starts the bridge's side again too.
* It holds `SAFE_N` high. A build configured with `-DBRIDGE_SAFE_START=1` on the `cmake` line holds it low, and the second revision of the chip then takes the safe start: the instruction cache stays empty and every fetch carries its address.
* The eight pins of the bus have pull-ups, and the line that tells that the bridge drives the bus has a pin that the board joins to nothing.
* The display and the button are wired to the analog header of the board, which has no pins soldered in: the button to GPIO41, SDA to GPIO42, SCL to GPIO43, RST to GPIO44, and D/C to GPIO45.

All switches of the board are off and its Pmod sockets are empty ([../asc2-kb/bus-protocol-v1.md](../asc2-kb/bus-protocol-v1.md), the rules for the devkit). A switch that is on ties an input of the chip to 3.3 V, and a Pmod board can drive against the bus.

### An RP2350 Board with PSRAM

```bash
cd firmware
cmake -S . -B build-psram -DPICO_SDK_PATH=$HOME/pico/pico-sdk -DPICO_BOARD=pimoroni_pico_plus2_rp2350 -DBRIDGE_MEM=psram
make -C build-psram
```

`BRIDGE_MEM` chooses the back end of `mem.h`: `array`, the default, keeps the RAM of the chip in the microcontroller, and `psram` in a PSRAM on chip select 1 of the RP2350, which the board file names, as `PICO_PSRAM_CS_PIN` in the SDK's files or as `PSRAM_CS_PIN`. A board whose chip select is a pin that the bridge uses does not build with either back end, since the bridge would drive the pin and select the PSRAM beside the flash: the SparkFun Pro Micro RP2350 has it on GPIO19, a pin of the debug port. At power-up the firmware reads the PSRAM's ID, sets it up in quad mode, finds its size from where its addresses wrap round, and writes and reads back two patterns over all of it. The RAM of the chip is then the size found, at most 8 MB. A part below 1 MB, no answer, or a bit that reads back wrong leaves the RAM in the array of 192 KB, as in the `array` build, and the flash is then written as in that build. The PSRAM shares the QSPI bus with the flash, and the bridge cannot reach it while the flash is written, for tens of milliseconds, far longer than the chip waits for an answer. So while the chip runs, this build raises STOP itself for each sector of the disk that it writes, waits until the chip asks for nothing, reads from the debug port that the CPU stands at rest, and lowers STOP after: a running kernel writes its disk as on the other builds, only slower. With the debug port locked, or without its wires, the bridge cannot see the CPU at rest, and such a write fails with a disk error instead. `save`, which writes many sectors, and `forget`, which erases the one sector of the image's note, still need the chip halted or held at rest first. No board with PSRAM is on the bench, so this back end has run only on the model of the test below.

### Beside the 8 MB Build of the Tang Nano 20K

The 8 MB build of the Tang Nano 20K gives the chip 8 MB of RAM, most of it in the SDRAM of its FPGA, and the bridge pairs with it ([../asc2-targets/tang-nano-20k/](../asc2-targets/tang-nano-20k/)). The firmware of an RP2350 with RAM in its array has this 8 MB mode as built above; the `psram` build, which keeps up to 8 MB in its PSRAM, has none. An RP2040 has the mode only in a build of its own:

```bash
cd firmware
cmake -S . -B build-window -DPICO_SDK_PATH=$HOME/pico/pico-sdk -DBRIDGE_WINDOW=0x2C000
make -C build-window
```

`BRIDGE_WINDOW` is the RAM that the bridge keeps beside the FPGA, the window: 176 KB in place of 192 KB, and the 16 KB between go to the stages of the mode and its code on core 1. With less than the 192 KB of a bridge alone, this build serves no chip without the FPGA: it holds the chip in reset when a request of the chip comes before the FPGA has paired, or when no FPGA has paired 2^22 of the FPGA's clocks, 155 ms, after the reset, and says so on the console:

```text
bridge: no FPGA has paired; the chip is held in reset
```

## Running a Program

A program for the boot ROM is a firmware image, as the assembler and [../asc2-tools/elf2fw/](../asc2-tools/elf2fw/) make them. With the firmware on the Pico and the design in the FPGA:

```bash
python3 -I host/bridge.py run ../asc2-firmware/hello
```

The script hands the image to the monitor, starts the chip, and becomes the terminal of the program. `ctrl+]` leaves it. Other forms:

```bash
python3 -I host/bridge.py run IMAGE --for 2
python3 -I host/bridge.py check IMAGE EXPECT
python3 -I host/bridge.py cmd stat
python3 -I host/bridge.py term
python3 -I host/bridge.py raw
python3 -I host/bridge.py disk put DISK_IMAGE
python3 -I host/bridge.py disk get DISK_IMAGE
```

* `run IMAGE --for 2` shows what the program prints in two seconds and ends. `--type TEXT` types a text to the program, and `--clock N` sets the clock of the chip first.
* `check IMAGE EXPECT` runs the program and compares what it prints with the file `EXPECT`. It prints one line, `passed` or `FAILED`, with the number of bus transactions and of those that broke off. `--input FILE` types the bytes of a file to the program, and `--for S` sets the longest time of the run in seconds. `--steps TRACE` first runs the instructions of a trace of the emulator one at a time and compares each with the trace, and `--keys "1c f0 1c"` sends bytes as a keyboard does; [../asc2-tests/Makefile](../asc2-tests/Makefile) uses both.
* `cmd LINE` gives the monitor one line and prints its answer. `cmd stat` prints the counters of the bus, the console, and the disk; `disk_errors` counts the disk commands that the bridge refused, and the kernel makes one at every start, when it looks for the size of the disk by reading past its end.
* `term` is the terminal of the program that runs.
* `raw` switches the console into the raw mode of the monitor and joins it with the script's standard input and output until the input closes. In that mode every byte passes unchanged both ways, Ctrl-A and the carriage return among them, until the host closes the serial port. It is for GDB on the console of a kernel with kgdb, or of Rach2 with its debug server: `target remote | python3 -I host/bridge.py raw` ([../asc2-linux/](../asc2-linux/), [../asc2-rach2/](../asc2-rach2/)).
* `disk put` writes a disk image into the flash of the Pico, and `disk get` reads the disk into a file. The image has the size of the disk, 256 KB unless the firmware was built with another `DISK_SECS`. Both read from the Pico's boot loader what its flash holds and refuse a flash with more than one image or a partition table that picotool lists, since picotool tells the end only of an image that carries it (a table with no entries may be printed with neither a partition nor the words "partition table", and is then not caught), and a disk that lies over the one image there. picotool looks for an image only at the places the boot loader looks, the start of the flash and those a partition table names, so it does not see a raw image with no such information, nor a second image at another place even if it has it, and these checks cannot find them: put the disk only on a Pico that holds the bridge's firmware alone; firmware from before these checks reports no `board=` and is refused at once. A step stopped once the Pico is in its boot loader names the command that restarts it, and a stopped `disk put` may have written part of the disk. `disk get` fails when the file it saves has not the size of the disk. `disk get` saves into a new file and puts it in the place of the old one only when it is whole and the same board answers again; when the board does not, the whole copy stays beside the old file and the message names it. A file of the disk's size whose read failed, or was stopped before its size was checked, stays too, and the message says that it was not checked and may not hold the board's disk. Since the new file takes the old one's place by a rename, `disk get` refuses a file that is a link, has other names or may not be written, and one that another file has replaced during the read; the new file keeps the old one's mode bits, not its owner, ACLs or extended attributes, and it is on the host's disk, the rename too, before the command ends (on macOS with F_FULLFSYNC, which asks the drive to write its own cache too; where the file system does not offer that, with fsync, and any other error of the flush stops the command). The file is checked to be the one that was there at the start, but one that takes its name between that check and the rename, or a write into the same file meanwhile, is replaced: nothing else may write the image while `disk get` runs. `disk put` loads a copy of the image that it makes beside it and measures first, so that a build that replaces the image meanwhile changes nothing; the image's folder must therefore be one that may be written, and an image of another size is refused before any copy. Both name to picotool the board's number that `stat` reports, as `board=`, so picotool works on that Pico and on no other.

The script needs Python 3. It finds the serial port by itself when one Pico is plugged in; `--port` names it otherwise. The disk commands also need `picotool`: the monitor tells where the disk is in the flash, and `picotool` restarts the Pico into its boot loader, moves the bytes, and starts the firmware again. The program that was loaded is gone after that.

## Running the System

The kernel of [../asc2-rach2/](../asc2-rach2/) needs its disk in the flash of the Pico. `make` there builds the kernel and the disk image:

```bash
python3 -I host/bridge.py disk put ../asc2-rach2/build/system.img
python3 -I host/bridge.py run ../asc2-rach2/build/rach2.bin
```

The shell answers after about three seconds, and a command takes about two: the Pico answers about 90000 requests of the chip a second. The disk keeps the files of a session, so the first command is needed again only for a new disk.

The Pico can keep the kernel as well, and then no script is needed:

```bash
python3 -I host/bridge.py save ../asc2-rach2/build/rach2.bin
```

`save` loads the image and tells the monitor to write it into the flash, below the disk. The Pico runs a kept image at every power-up (`forget` in the monitor removes it), and `make install` in [../asc2-rach2/](../asc2-rach2/) does both steps. The display shows the console of the chip while no program draws on it.

Linux with the MMU, of [../asc2-linux/](../asc2-linux/), needs a larger disk: its kernel and a file system with the programs of `session1`. `make board-disk` in [../asc2-tests/linux-mmu/](../asc2-tests/linux-mmu/) writes it from the kernel and the programs of that suite and prints its number of sectors of 4 KB; it refuses a disk of more than 920. `disk put` takes only an image of the disk's size, so the firmware of the RP2350-Tiny, with 4 MB of flash, is built with that number:

```bash
SECS=$(( $(wc -c < ../asc2-tests/linux-mmu/build/board-disk.img) / 4096 ))
cd firmware
cmake -S . -B build-tiny -DPICO_SDK_PATH=$HOME/pico/pico-sdk -DPICO_BOARD=waveshare_rp2350_tiny -DDISK_SECS=$SECS
make -C build-tiny
```

The disk then fills the last sectors of the flash, the kept image and its note the 69 below, and the firmware has the rest at the bottom: with a disk of 920 sectors, 140 KB. The kernel needs 8 MB of RAM, which only the 8 MB build of the Tang Nano 20K gives the chip ([../asc2-targets/tang-nano-20k/](../asc2-targets/tang-nano-20k/)). Paired with this firmware, the SDRAM of its FPGA holds the RAM from 0x2C000 up, the 176 KB below stay in the bridge, and the disk's buffer may lie anywhere, as the section on the 8 MB mode below says. `make board-session1` in [../asc2-tests/linux-mmu/](../asc2-tests/linux-mmu/) runs the disk on `asc_reftrace_tang`, the machine of that board unpaired, whose disk reaches only the 192 KB at the bottom of RAM. On the board, the loader of [../asc2-linux/boot/](../asc2-linux/boot/) reads the kernel from the disk:

```bash
python3 -I host/bridge.py disk put ../asc2-tests/linux-mmu/build/board-disk.img
python3 -I host/bridge.py run ../asc2-linux/boot/build/loader.bin
```

Any serial terminal works too. What is typed goes to the console of the chip. `ctrl+a` starts one line for the monitor, which answers with a line that begins with `ok` or `err`.

## Stopping and Stepping

The monitor can hold the CPU between two instructions and let it run them one at a time. This is the start of the smoke program:

```text
bridge> run stopped
ok run
bridge> step 2
fetch 800000: 00000990
fetch 800004: 80020991
ok step 2
bridge> go
ok go
```

* `run stopped` resets the chip and holds its CPU before the first instruction. `stop` holds a CPU that runs, after the instruction that it is in.
* `step` runs one instruction, and `step N` runs N of them, 256 at most. Every line is a request that the CPU has sent: a `fetch` with the address and the instruction, a `read` or a `write` with the address and the value. The addresses are physical. The step that takes the first letter of the greeting shows `read 001000: 48` after its fetch.
* `go` lets the CPU run on.

`regs` reads the debug port of the chip and answers with one line: `ip`, the instruction that ran last (`inst`), the cause of the last trap (`cr5`), `flags`, `cr0`, the state of the CPU, whether it is halted or has stopped after a double fault, the status of the last transaction, the state of the bus unit, `at_rest`, which is 1 between two instructions, and then every register: `r0` to `r7`, `fp`, `ksp` (the kernel's `sp`), `lr`, `usp` (the user's `sp`), and `cr1` to `cr4`. The values are in hex, and the header comment of [ttsky26e-almurut2/src/asc_soc.sv](https://github.com/toksaitov/ttsky26e-almurut2/blob/main/src/asc_soc.sv) describes the fields. After a step `inst` is the instruction that has run and `ip` the address of the next one. The bits belong to one moment only while the CPU is stopped; `stopped` in the answer says whether it is. The port does not show memory; the bridge holds the memory itself. It needs three wires, from GP18, GP19, and GP20 of the Pico to pins 1, 3, and 5 of the board's header; without them `regs` says that the port shows only zeros. A kernel can lock the port (`cr8`): `regs` then answers `locked=1` and shows no register until the chip gets a reset, and the stepper writes on the display that the port is locked. `cr0` in the answer has all six of its bits; the port carries the two upper ones at its end.

A step itself shows what the CPU asks of the bridge. The timer of the chip counts on while the CPU is held, so a program that allows interrupts often takes the timer's interrupt at a step. A CPU that is halted and waits for an interrupt fetches nothing, and `step` says so. [../asc2-kb/bridge-design.md](../asc2-kb/bridge-design.md) tells how the bridge makes a step.

## Keyboard

The chip has a receiver for a PS/2 keyboard, and the bridge plays the keyboard on two pins. `key` sends the bytes that follow it, in hex:

```text
bridge> key 1c f0 1c
ok key 3
```

These three are a press and a release of the key A. On the bench the two pins need two wires that the bus does not need, from GP16 and GP17 of the Pico to pins 6 and 26 of the header of the DE10-Lite. Without them the chip sees a keyboard that sends nothing.

## A Display and a Button

The bridge serves a display of 128 by 64 pixels (an SSD1306 or an SH1106) and a push button as devices of the machine. A program draws into a frame memory or asks the bridge to draw characters, rectangles, and pictures, shows the frame with one write, reads the button, and can sleep until a press. They are devices of the bridge, as every device of the machine is, so the chip needs no pins for them. [../asc2-kb/screen-and-button.md](../asc2-kb/screen-and-button.md) lists the registers, and [../asc2-demos/](../asc2-demos/) has programs that use them.

The display has four or six wires: its VCC to the 3V3 pin of the Pico (pin 36), its GND to a ground pin (pin 38), SDA to GP26 (pin 31), SCL to GP27 (pin 32), and on a display with six pins RST to GP21 (pin 27) and D/C to GP28 (pin 34). The button joins GP22 (pin 29) to the ground pin next to it (pin 28).

The monitor has commands to check both without a program:

```text
bridge> oled Hello
ok oled at 0x3c
bridge> button
ok button down=0 presses=2
```

* `oled` starts the display and shows the text that follows; without a text it draws a border around the screen. It works while the chip is held in reset. From then on the last row shows the button: `up` or `down`, and the number of presses.
* `button` answers with the same two numbers.
* `press` plays a press of the button for 100 ms, and `press N` for N ms, as if a finger did it. The tests use it.
* `frame` prints the frame that went to the display last, as 64 rows of `#` and `.`, and the number of frames. `bridge.py check --frame FILE` compares it with a file.
* `shift N` moves the columns of the picture by N. A display with an SH1106 needs 2, which the firmware starts with since the display of the bench is one (its left two columns were off the glass with 0); a display with an SSD1306 needs `shift 0`.
* `stepper on` makes the button a debugger: the CPU stops, each press runs one instruction, and the display shows the address of the next instruction, the instruction that ran, the flags (a letter for each that is set, of `CZSOIU`), the cause of the last trap, and the count of steps. It needs the three wires of the debug port. `stepper off` gives the button back to the program, and `go` also lets the CPU run on.

A display with six pins is built for one of two ways to talk, and its board does not always say which. The firmware resets the display and asks for it on I2C at both addresses. If no display answers, it sends the same bytes with SCL as a clock and SDA as a data line, which is the other way; a display cannot answer that way, so `oled` then says to look at the display:

```text
ok oled sent over the clock and the data line; no display answered at 0x3c or 0x3d, and a display cannot answer this way, so look at it
```

## What the Bridge Gives the Chip

* RAM: 192 KB. It keeps its bytes over a reset of the chip. Paired with the 8 MB build of the Tang Nano 20K, the chip has 8 MB, of which the bridge keeps the 176 KB below 0x2C000.
* The boot ROM: the text section of the image that the monitor has loaded. At every reset of the chip the data section of the image is copied to its place in RAM.
* The console: the USB serial port. The bridge keeps up to a kilobyte of typed bytes for a program that does not read yet, so the lines of a session can be typed ahead or sent at once. A longer text arrives whole if the program reads: the bridge then reads the port only as fast as the program takes its input. A program that takes nothing for half a second with the kilobyte full loses the bytes that come, so that the monitor can always be reached.
* The disk: 64 sectors of 4 KB in the last 256 KB of the flash of the Pico, or the number that `-DDISK_SECS` gives the build. They keep their bytes without power. A build whose firmware would reach into them or into the kept image below them fails at the link ([firmware/fits.ld](firmware/fits.ld)).
* The clock of the chip: the system clock of 150 MHz divided by a whole number from 2 up, 37.5 MHz after power-up; the monitor's `clock 3` gives 50 MHz. On the Tang Nano 20K, `make board-tang-8m` and `make board-tang-8m-linux` pass at both.
* The reset: 32 clocks long. Rule 5 of the bus asks for 20 at least; the chip ignores a pulse shorter than 8.
* A watchdog: when a transaction has broken off and the chip sends nothing for a second, the bridge resets the chip and says so on the console. On the demo board it also watches `BUS_OFF`: when the second revision of the chip has given the bus up, the bridge resets it and says so.
* `STOP`, the pin that holds the CPU between two instructions, and the two lines of a keyboard.
* A screen of 128 by 64 pixels with a frame memory and drawing of characters, rectangles, and pictures, and a push button with an interrupt.

On an RP2040 an image can have 44 KB: the chip's 192 KB of RAM, the frame memory of the screen, and the image share the 264 KB of the RP2040, and 148 bytes stay free in the plain build and 6352 in the build with `-DBRIDGE_WINDOW=0x2C000`. On an RP2350, of the demo board or of the bench, the limit is 272 KB, and about 19 KB of its 520 KB stay free with the 8 MB mode. A firmware with the 8 MB mode takes only an image whose data section ends below 0x2C000, paired or not, since the bridge puts the data section in place at every reset of the chip, before an FPGA pairs.

## Beside an FPGA with 8 MB

In the 8 MB mode the first request after each reset of the chip decides how the bridge works until the next one. In the 8 MB build of the Tang Nano 20K the FPGA stands between the chip and the bridge and is the only master of the link between them: when the chip leaves its reset, the FPGA pairs by writing the pairing word to the bridge's place `OWN_PAIR`, and holds the chip's first request meanwhile. RAM is then 8 MB: the bridge keeps the window below 0x2C000, with the boot ROM and the devices, and the FPGA keeps the rest in its SDRAM and forwards every other request of the chip to the bridge. Besides those forwards the FPGA makes requests of its own, which bit 1 of the header marks: [../asc2-targets/tang-nano-20k/Readme.md](../asc2-targets/tang-nano-20k/Readme.md) lists their places, their blocks of up to 64 words and the times within which the bridge answers them. When a request of the chip comes first, as with the Tang Nano 20K's design of `make build` or with the DE10-Lite, the bridge works alone with its 192 KB, as a bridge without the mode does; only the RP2040's window build holds the chip instead.

Paired, the bridge reaches the FPGA's RAM only through the FPGA:

* The disk. A buffer may lie anywhere in RAM. The bridge copies the part below the window itself, and the part above through the copy stage, a sector in its RAM: core 0 posts a copy order, the run of words and the direction, and the FPGA reads it, moves the words between its RAM and the stage, and ends it. One order lives at a time, for the disk or the monitor. The disk's sums cover the whole sector, both parts. An order that has not ended 2^23 of the FPGA's clocks, 311 ms, after its posting has failed, and the command ends with an error. The stage stays taken for 3328 us after core 0 cancels a failed order, by when the FPGA's last write of that order has landed, in its RAM or in the stage, so the next order cannot meet it.
* Pictures. A blit whose picture lies in the FPGA's RAM, whole or in part, gets the answer `STAGE`, which only the FPGA sees. The FPGA brings the picture's words into the picture stage, 257 words in the bridge's RAM, and sends the request again, and the bridge draws from the window and the stage.
* The monitor. `peek` reaches all of RAM, the part above the window through a copy order. `poke` writes above the window only while the CPU is held between two instructions: after `run stopped`, or after `stop` once the debug port has read `at_rest` with `STOP` held. `go`, `step`, the stepper's button and a reset of the chip end that. Under `halt` the chip is in reset and the FPGA unpaired, and both commands refuse an address above the window.
* The reset. Every reset of the chip drops the pairing, the order and the stages, and the FPGA drops its side at the same reset.

## The Wires and the Sums

The bridge tests the wires to the chip at power-on, and the sectors of the disk at every command. [../asc2-kb/errata.md](../asc2-kb/errata.md) tells why.

At power-on, before the chip leaves its reset, the bridge tests every wire that it can see with the chip held there ([firmware/wires.h](firmware/wires.h)): the eight wires of the bus and ACK, which the bridge drives, and REQ, UIO_OE, and on the demo board FRAME and BUS_OFF, which the chip in reset holds low. The bench boards have no pins for FRAME and BUS_OFF. The bridge first pulls each wire up and then down: a wire of the bridge must follow the pull, and a wire of the chip must stay low. It then drives the bus and ACK one wire at a time, to 1 and then to 0, with the other eight pulled the other way, and reads each wire back: a wire that follows the driven one is joined to it, and no two wires are ever driven against each other. The test takes about a millisecond. A wire that fails keeps the chip in reset, and the monitor names it on the console once the host opens the port; `run` then refuses with the same words:

```text
bridge: the test of the wires has failed, and the chip stays in reset: D3 reads 0 with the pull-up: something holds it low
```

`wires` in the monitor holds the chip in reset and runs the test again. It answers with the wires that have passed, or with the first that has failed; after a pass `run` starts the chip again:

```text
bridge> wires
ok wires D0 D1 D2 D3 D4 D5 D6 D7 ACK REQ UIO_OE
```

A wire of the bus cut between the two sides passes the test: the bridge sees its own end only, and the chip in reset drives none of the bus.

The CPU reads and writes the buffers of the disk over the bus, so the disk's sum register at `0xFF0080` checks each sector from end to end by its sum, the sum of its 1024 words modulo 2^32. After a read the kernel writes the sum of what it has read, and the bridge compares it with the sum of the sector that it has put in RAM; a difference sets `0x4` in the disk's status. Before a write the kernel writes the sum of its buffer, and the bridge writes the sector only if the buffer in its RAM has that sum, and otherwise ends the command with `0x6`. A write for which the kernel has written no sum since the command before it, as a kernel from before the sums does, is written unchecked, so that a bridge newer than its kernel still writes the disk. Core 0 adds up the bridge's sums; core 1, which answers the bus, only keeps and compares them. rach2 ([../asc2-rach2/sys/disk.c](../asc2-rach2/sys/disk.c)), xv6 ([../asc2-xv6/ide.c](../asc2-xv6/ide.c)), and Linux, its driver ([../asc2-linux/linux/drivers/block/alm_disk.c](../asc2-linux/linux/drivers/block/alm_disk.c)) and its loader ([../asc2-linux/boot/loader.s](../asc2-linux/boot/loader.s)), send the sums and run a command whose sums differ again, three times in all. `cmd stat` counts the differences: `read_sum_errors` and `write_sum_errors`, each with the time of the last one in microseconds since the reset of the chip (`read_sum_us`, `write_sum_us`) and its sector (`read_sum_sec`, `write_sum_sec`).

A sum costs the CPU about 3400 requests on the bus, some 2400 instructions and 1024 loads, which take 31 ms at the 110000 requests a second of an RP2040. A sector that the kernel reads or writes costs that much more, and the disk moves at most about 30 sectors, 120 KB, a second.

## Checking

```bash
make -C firmware/test
```

This builds [devices.h](firmware/devices.h) and [mem_array.c](firmware/mem_array.c) for this computer next to the emulator's model of the bridge and gives both the same four million random requests: reads, writes, and fetches of every size at every kind of address, in kernel and in user mode, with typing on the console, disk commands, and resets between them. Every answer, every value read, the interrupt line, the console output, and at the end all of RAM and the disk must be equal. It needs a C compiler and no Pico. It also runs [mem_psram.c](firmware/mem_psram.c) on a model of the PSRAM ([firmware/test/psram_model.c](firmware/test/psram_model.c)) of 8 MB, of 2 MB, of 512 KB, with none, and of 8 MB with a stuck bit, and checks the size that the firmware finds in each, that the last word of RAM is read and written, and that RAM starts out zero. It sends each of the 256 byte values through the console in the raw mode ([firmware/console.h](firmware/console.h) and [devices.h](firmware/devices.h)), from the serial port to the CPU and back, and each must arrive unchanged. The same command checks the pins of the demo board: the chip's [ttsky26e-almurut2/info.yaml](https://github.com/toksaitov/ttsky26e-almurut2/blob/main/info.yaml), from its clone beside this repository ([../chip.mk](../chip.mk)), says what each pin of the chip is, the netlists of the two versions of the board ([../asc2-kb/tt-devboard-netlists.txt](../asc2-kb/tt-devboard-netlists.txt)) say which GPIO the board joins it to, and [firmware/pins.h](firmware/pins.h) must have that number. It runs the test of the wires ([firmware/wires.h](firmware/wires.h)) for each of the three boards against the chip itself, its sources in Verilator held in reset, with each wire in turn stuck low or high, cut, or joined to the next, and each run must name the wire and never drive one against the chip; this part needs Verilator 5.

Last it runs `bridge.py term` on a pseudo-terminal in place of the port, with a line already waiting in the port when the script opens it, and `term` must show that line. The script sets the port raw with `TCSANOW`, since the default, `TCSAFLUSH`, drops what has come and not been read, and the bridge prints the failure of its test of the wires just as the port opens.

Then it runs the steps of `bridge.py check --steps` against a stand-in for the bridge ([host/steps_test.py](host/steps_test.py)). The CPU is held from the start, so it must send no request until the first step, and none after `stop`. The steps count its requests by `trace` and the repeats of `stat`, not by `requests` of `stat`, which counts the transactions of the FPGA of the 8 MB build as well: a bridge with the 8 MB mode keeps those out of `trace`, and a bridge without it keeps the one it gets, the FPGA's pairing write to `OWN_PAIR`, which the steps leave out. The stand-in plays a board with no such FPGA, that FPGA beside a bridge without the 8 MB mode, and the two paired; on each a request of the CPU while it is held, one after `stop` and a repeat after `stop` must fail the steps.

The same command checks the 8 MB mode, whose devices it builds as an RP2350 has them, with the picture stage, in three tests: [firmware/test/load_test.c](firmware/test/load_test.c), [firmware/test/monitor_test.c](firmware/test/monitor_test.c) and [firmware/test/stage_test.c](firmware/test/stage_test.c), each also on a copy of the firmware with a fault planted in it, which the test must notice:

```text
load_test: the load ends at 0x2c000 with RAM of 0x30000: the last byte below it loads, a byte more is refused
load_test: the load ends at 0x2c000 with RAM of 0x2c000: the last byte below it loads, a byte more is refused
load_test: the load ends at 0x30000 with RAM of 0x30000: the last byte below it loads, a byte more is refused
load_test: the live load and the kept image both take the bound
load_test: the planted fault (the 8 MB mode bounds the load by the bridge's RAM) was noticed
monitor_test: 4 places in bridge.c lower STOP
monitor_test: poke reaches the FPGA's memory only after a reading at rest with STOP held, and every way that lets the CPU go takes that back
monitor_test: the planted fault (a go that keeps the authorization) was noticed
monitor_test: chip_halt pulls ACK low and never drives it, and a planted drive was noticed
stage_test: the picture stage took only its picture's words 0 to 256, the sums caught every flipped word of a sector across the window, a write with no sum was written as an older driver needs, and a failed order kept the stage until its last block had landed
stage_test: the planted fault (a stage of 258 words) was noticed
stage_test: the planted fault (a stage that takes any number) was noticed
stage_test: the planted fault (a wrong sum after a read is taken) was noticed
stage_test: the planted fault (a write through the stage with no check of its sum) was noticed
stage_test: the planted fault (a write whose sum was given taken unchecked) was noticed
stage_test: the planted fault (a write with no sum refused) was noticed
stage_test: the planted fault (a failed order that frees the stage by its posting's time) was noticed
```

They check the bound of the load, where an image whose data section ends at the last byte below the bound loads and one byte more is refused: in the 8 MB mode the bound is the paired window, 0x2C000, both on an RP2350, whose RAM goes to 0x30000, and on an RP2040 built with `BRIDGE_WINDOW=0x2C000`, and without the mode it is the bridge's RAM; the monitor's writes above the window, refused while the CPU runs, allowed once the debug port reads `at_rest` with `STOP` held, and refused again after `go`, `step` and the stepper's button; and the picture stage, which takes only the words of the live picture and at most 257 of them, with the disk's sum and flip registers on a sector that lies partly in the window and partly in the FPGA's RAM, and a failed order, after which the stage stays taken until a block that came in while the order was live has landed.

The firmware as a whole is checked on the bench: `make board-suite` in [../asc2-tests/](../asc2-tests/) runs the smoke program, the C programs, and the sessions of the kernel on the board and compares what each prints with what it prints on the emulator. It also steps through the start of one program and compares every instruction with the emulator's. `make board-keys` there checks the keyboard and needs its two wires. `make board-button` and `make board-screen` check the button and the screen: the first plays two presses, and the second compares the frame that went to the display with the emulator's.
