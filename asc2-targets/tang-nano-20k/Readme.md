Almurut II on the Tang Nano 20K
===============================

This directory contains the Apio project that puts the chip of Almurut II into the GW2AR-18 FPGA of a Sipeed Tang Nano 20K board. The FPGA holds the Tiny Tapeout top module unchanged, and a Raspberry Pi Pico or another RP2040 or RP2350 board on jumper wires does the work of the microcontroller of a Tiny Tapeout board: it gives the clock and the reset and serves memory and devices over the bus. The wires and the firmware of the bridge are the ones of the [DE10-Lite](../de10-lite), and the build needs only Apio, which runs on macOS, Linux, and Windows. On 2026-11-29 the board suite of [../../asc2-tests/](../../asc2-tests/) passed on this board beside an RP2350: all 49 checks and 75.6 million requests on the bus, none broken off and none repeated, with the clock from the bridge and the delays on.

## Layout

* [asc2.sv](asc2.sv): the top module of the board. It gives the pins of the board, its clocks, its keys, and its LEDs to [../fpga-common/bridge_wires.sv](../fpga-common/bridge_wires.sv), which holds the chip, the delays of its pins, and the guard of the bus. Its header comment lists every wire to the bridge.
* [key_toggle.sv](key_toggle.sv): a key of the board in the place of a slide switch. Each press turns a choice over.
* [files.f](files.f): the two modules of the board, and the two that every FPGA board shares ([../fpga-common/](../fpga-common)). The Makefile adds the files of the chip after them, in the order of the chip's [info.yaml](https://github.com/toksaitov/ttsky26e-almurut2/blob/main/info.yaml).
* [asc2.cst](asc2.cst), [asc2.sdc](asc2.sdc), [apio.ini](apio.ini): the pins, the clocks, and the Apio project. The Makefile copies them and the source files into `build/apio` and runs Apio there, as Apio wants every file of a project in one directory tree.
* [tb/asc2_tb.sv](tb/asc2_tb.sv): a test of the top module against a small model of the bridge, with models of the two parts of the FPGA that the top module names ([tb/gowin.sv](tb/gowin.sv)). The model of the bridge and the steps of the test are the ones that every FPGA board shares ([../fpga-common/tb/](../fpga-common/tb)).
* [Makefile](Makefile): the build, the upload, lint, and the test.

The chip itself, with its top module, is in its own repository, [ttsky26e-almurut2](https://github.com/toksaitov/ttsky26e-almurut2), and the Makefile reads it from a clone beside this repository ([../../chip.mk](../../chip.mk)). The firmware of the bridge is in [../../asc2-bridge/](../../asc2-bridge/).

## What the Board Adds to the Chip

* The clock of the chip is chosen by the key `S1`. After the FPGA has taken the design it is the clock wire from the bridge, as on a Tiny Tapeout board, where the microcontroller of the board gives the clock. A press of `S1` changes it to the 27 MHz clock of the board divided by 2, 13.5 MHz, and the next press changes it back.
* The key `S2` turns off the delays of a Tiny Tapeout board between the pins and the chip, and the next press turns them on again. With them every input of the chip but its clock and every output comes 10 to 15 ns later, as through the pads and the multiplexer of a Tiny Tapeout chip, for which Tiny Tapeout names up to about 10 ns each way ([../../asc2-kb/tt-io.md](../../asc2-kb/tt-io.md)). After the FPGA has taken the design they are on.
* A press of either key counts only while the bridge holds the chip in reset, so neither choice changes under a running chip.
* STOP has one source, a wire from the bridge. The monitor of the bridge uses it for its commands `stop` and `step`. The board has no third key for it.
* The two lines of the keyboard and the two inputs of the debug port have pull-ups: without their wires the chip sees a keyboard that sends nothing and a debug port whose clock never rises. The reset has a pull-down on the board: without its wire the chip stays in reset and drives nothing.
* A guard on the bus, the same as on the DE10-Lite. The bridge raises one more wire while it drives the eight wires of the bus, and the FPGA keeps its drivers off during that time.
* The LEDs show the wires: `LED0` the clock is the bridge's, `LED1` the delays are on, `LED2` the reset, `LED3` STOP, `LED4` ACK, `LED5` REQ.
* The chip is built of logic cells and registers only, as on the shuttle ([apio.ini](apio.ini)). It takes 47 % of the logic cells of the FPGA: 9,685 of 20,736, with 2,918 registers.

## The Wires

The board has two rows of 20 pins, which Sipeed's schematic names `J5` and `J6`. `J5` is the row whose pin next to the USB socket is the 5 V of the board. The place of a pin in its row is counted from the USB socket. With the side of the chips up and the USB socket to the left, `J5` is the far row, beside the key `S2`, and `J6` the near one, beside the key `S1`. The numbers that the board prints beside its pins are the pins of the FPGA; on the first boards (version 3920) eight of them are printed wrong, so count the places.

```
J6
place  1    2    3    4      5    6     7     8    9    10     11   12   13   14   15    16    17    18    19     20
FPGA   73   74   75   85     77   15    16    27   28   25     26   29   30   31   17    20    19    18    3.3 V  GND
wire   D0   D1   -    KBD    CLK  -     -     D2   D3   DEBUG  RST  D4   D5   D6   -     -     -     -     -      GND
                      CLOCK                             CLOCK
Pico   GP2  GP3       GP16   GP1              GP4  GP5  GP18   GP0  GP6  GP7  GP8                                 GND
```

```
J5
place  1    2    3    4      5    6     7     8     9    10    11   12   13   14   15   16     17      18      19     20
FPGA   5 V  GND  76   80     42   41    56    54    51   48    55   49   86   79   GND  3.3 V  72      71      53     52
wire   -    -    -    KBD    D7   REQ   IRQ   STOP  -    ACK   -    -    -    -    GND  -      BRIDGE  CHIP    DEBUG  DEBUG
                      DATA                                                                     DRIVES  DRIVES  DATA   DATA
                                                                                                               IN     OUT
Pico                  GP17   GP9  GP10  GP12  GP13       GP11                      GND         GP14    GP15    GP19   GP20
```

That is 21 wires and two grounds, each a plain jumper wire without a resistor. The 5 V pin and the two 3.3 V pins of the board take no wire: a wire of the bridge on one of them can destroy a pin of the bridge. The grounds are on the last pin of `J6` and on place 15 of `J5`. The ground beside the 5 V pin takes none of these wires and is free for the ground leg of a push button.

The bridge is the firmware of [../../asc2-bridge/](../../asc2-bridge/) without a change: the bench build for a Pico, whose pins the two tables name, or the one for a Waveshare RP2350-Tiny ([../../asc2-bridge/Readme.md](../../asc2-bridge/Readme.md)). On an RP2350-Tiny the keyboard and the debug port are one pin higher than on a Pico: GP17 and GP18 for the keyboard, and GP19, GP20, and GP21 for the debug port.

Each wire has its pin for a reason, from Sipeed's schematic of the board (versions 3921 and 3923):

* The clock is on a clock pin of the FPGA (77). Its neighbours in the row carry a wire that seldom changes and no wire at all: on the DE10-Lite a clock wire beside the wires of the bus picked up edges from them.
* The reset is on the one pin that the board pulls down (26, with 5.1 kΩ). Until the bridge drives it, the chip is in reset and the FPGA drives no wire of the bus.
* The two lines of the keyboard are on the two pins that the board pulls up with 10 kΩ (85 and 80), which also go to the slot of the memory card.
* The eight wires of the bus, REQ, ACK, and the two wires of the guard are on pins that go nowhere else (71 to 74) or only to the socket of the LCD (27 to 31, 41, 42, 48).
* IRQ and STOP (56 and 54) are also inputs of the audio amplifier of the board, which the FPGA keeps off by a low level on pin 51.
* The three wires of the debug port (25, 53, 52) also go to the HDMI socket through resistors.

So the slot of the memory card, the socket of the LCD, and the HDMI socket stay empty. Twelve pins take no wire: three that the USB debugger of the board also uses (75, 76, 86), the six of the LEDs, the one of the colour LED (79), the one of the backlight of an LCD (49), and one of the amplifier (55), beside its pin 51.

## Checking

```bash
make lint-local
make test
```

`make lint-local` runs Verilator's lint with `-Wall` on the board's modules and the chip. `make test` runs the seven steps that every FPGA board shares ([../fpga-common/tb/bridge_tb.svh](../fpga-common/tb/bridge_tb.svh)) with each of the two clocks, and then the same again without the delays: a program of three instructions over the shared wires, the reset, STOP, a step of one instruction as the bridge makes it, the guard, the wires of the keyboard, the wires of the debug port, and the LEDs. It presses the two keys as a hand does, and checks that a press outside the reset changes nothing. Both need Verilator 5 and no Apio.

## Building and Loading

The build needs [Apio](https://fpgawars.github.io/apio/docs) 1.6 with its packages, GNU Make, and a shell:

```bash
pip install apio
apio packages install
```

With them:

```bash
make build
make upload
```

`make build` makes `build/apio/_build/default/hardware.fs` with Yosys and nextpnr, and `make upload` loads it into the FPGA over the USB cable of the board. The design is gone when the board loses power, and the flash of the board keeps the design that it had. The command that Apio has for this board writes the flash; [apio.ini](apio.ini) names one that does not.

After power comes on, the FPGA holds the design of its flash until `make upload` has run, and that design may drive the pins of the two rows. So the board gets its power and its design first, and the bridge gets its power after that.

After routing, the clock of the chip reaches 61 MHz in the report of nextpnr, `build/apio/_build/default/hardware.pnr`, where the bridge gives at most 25 MHz. The report names no figure for the 199.8 MHz clock of the delays, whose registers follow one another directly. `apio report` fails on this project in Apio 1.6.0 with a division by zero, so the Makefile has no target for it.
