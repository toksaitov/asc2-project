Sipeed Tang Nano 20K: the board, its FPGA, and its tools
========================================================

All facts retrieved 2026-11-28 unless a line says otherwise.
Repository paths are relative to [asc2-kb/](./).
"computed" marks a number I derived. It is not stated in a source.
"inference" marks a conclusion not stated in a source.
"wiki" is https://wiki.sipeed.com/hardware/en/tang/tang-nano-20k/nano-20k.html.
"schematic" is Sipeed's schematic of the board, which has three versions in https://dl.sipeed.com/TANG/Nano_20K/2_Schematic/: `archived/Tang_Nano_20K_3920_Schematics.pdf`, `v3921_3922/Tang_Nano_20K_3921_Schematics.pdf`, and `v3923/Tang_Nano_20K_3923_Schematics.pdf`.
The target that uses these facts is [../asc2-targets/tang-nano-20k/](../asc2-targets/tang-nano-20k).

## 0. Key facts and risks (read first)

* The FPGA is a Gowin GW2AR-LV18QN88C8/I7 with 20736 LUT4 and 15552 registers. The chip of Almurut II with the wires to the bridge takes 9048 LUT4 (44 %, computed) and 2921 registers. [src: wiki; section 6 below]
* Every I/O bank of the FPGA is at 3.3 V on this board, so the pins join the 3.3 V pins of an RP2040 or an RP2350 with plain wires. [src: wiki, pin picture `tang_nano_20k_pinlabel.png`, legend "BANK0 to BANK6, VIO = 3.3V"]
* The board has two rows of 20 pins, `J5` and `J6` in the schematic. 34 of the 40 are pins of the FPGA. Only four of them go nowhere else on the board (71, 72, 73, 74); every other one is shared with a part of the board. Section 3 has the list. [src: schematic, all three versions]
* `J5` place 1 is the 5 V of the USB socket. A 3.3 V pin of a bridge on it can be destroyed. `J5` place 16 and `J6` place 19 are the 3.3 V of the board. [src: schematic]
* Each ground pin of the rows sits beside a power pin: `J5` place 2 beside the 5 V, `J5` place 15 and `J6` place 20 beside a 3.3 V. [src: schematic]
* The numbers printed on the bottom of the first boards (version 3920) are wrong at eight pins. A pin is found by counting its place from the USB socket, never by the print. [src: `v3921_3922/readme.txt`: "A silkscreen labeling error on the bot side of the PCB was also corrected"; wiki picture `tang_nano_20k_3920_bot.png` against the schematic]
* The command that Apio has for this board writes the flash of the board. The project names its own command, which loads the FPGA only. [src: section 5 below]
* The design in the flash of the board runs after every power-up until a design is loaded, and it may drive the pins of the two rows. The bridge gets its power, or leaves its USB loader, only after the FPGA holds our design. [inference from the schematic and from loading to RAM]
* Proven on a board on 2026-11-29: `make upload` loads the design from macOS, and the board suite passed on a Tang Nano 20K with an RP2350 bridge, all 49 checks and 75.6 million requests, none broken off and none repeated, with the clock of the bridge at 12.5 MHz and the delays on. [src: this work, 2026-11-29]

## 1. The FPGA

* Part: GW2AR-LV18QN88C8/I7, a GW2A-18 with memory in the same package, in a QFN88. "LV" is the 1.0 V core. [src: wiki]
* 20736 LUT4, 15552 registers, 2 PLLs. [src: wiki; nextpnr reports the same counts for the device, section 6]
* The wiki's table also names 41472 bits of shadow RAM, 828 kbit of block RAM in 46 blocks, 48 multipliers of 18 by 18 bits, and a 64 Mbit SDR SDRAM in the package. Our design uses none of them. [src: wiki]
* The name of the device for the open tools is `GW2A-18C`, in the family `GW2A`. [src: Apio's definition of the board `sipeed-tang-nano-20k`; `gowin_pack -d GW2A-18C` in the build log]

## 2. The board

* Clock: a 27 MHz oscillator on pin 4 of the FPGA. [src: schematic; wiki]
* USB: a BL616 microcontroller is the USB debugger of the board. It gives JTAG to the FPGA and a serial port, with the FPGA's transmit line on pin 69 and its receive line on pin 70. [src: schematic; wiki]
* Flash: 64 Mbit, which holds the design that the FPGA takes at power-up. [src: wiki]
* Keys: `S1` on pin 88 and `S2` on pin 87. A pin is high while its key is pressed: the key joins it to 3.3 V through 330 Ohm, with 1 kOhm to ground and 100 nF. [src: schematic]
* LEDs: six, `LED0` to `LED5`, on pins 15, 16, 17, 18, 19, 20. Each is lit while its pin is low: pin, 510 Ohm, LED, 3.3 V. [src: schematic]
* Other parts on pins of the two rows: a socket for a memory card, a socket for an RGB LCD, an HDMI socket, a MAX98357A audio amplifier, and a WS2812 colour LED. [src: schematic; wiki]
* The shells of the USB socket and the HDMI socket are ground. [src: schematic]
* The first version in the field is 3920. Versions 3921 and 3922 share one schematic; the number changed with the maker of the board, and the print on the bottom was corrected. Version 3923 corrects names in the schematic. The pins of the two rows are the same in every version. [src: `v3921_3922/readme.txt`; `v3921_3922/Schematic_Update_Note.txt`; `v3923/Schematic_Update_Note.txt`; the three schematics]

## 3. The two rows of pins

A place is counted from the USB socket. Seen from the side of the chips with the USB socket up, `J6` is the left row, beside the key `S1` and the LEDs, and `J5` is the right row, beside the key `S2`. Seen from the side of the pins, they change sides. [src: wiki, pin picture; schematic] The pins that Almurut II uses, and the reason for each, are in [../asc2-targets/tang-nano-20k/Readme.md](../asc2-targets/tang-nano-20k/Readme.md).

```text
J6 place  1   2   3   4   5   6   7   8   9   10  11  12  13  14  15  16  17  18  19     20
FPGA pin  73  74  75  85  77  15  16  27  28  25  26  29  30  31  17  20  19  18  3.3 V  GND

J5 place  1    2    3   4   5   6   7   8   9   10  11  12  13  14  15   16     17  18  19  20
FPGA pin  5 V  GND  76  80  42  41  56  54  51  48  55  49  86  79  GND  3.3 V  72  71  53  52
```

What else each pin touches on the board [src: schematic, versions 3921 and 3923]:

* 71, 72, 73, 74: nothing.
* 75, 76, 86: the BL616 debugger. Keep wires off them.
* 85 and 80: two data lines of the socket of the memory card, each with 10 kOhm to 3.3 V.
* 77, 27, 28, 29, 30, 31, 41, 42, 48: only the socket of the LCD. 77 and 76 are clock pins of the FPGA.
* 25: the HDMI CEC line through 100 Ohm, with 27 kOhm to 3.3 V.
* 26: the HDMI hot-plug line through 2.2 kOhm, with 5.1 kOhm to ground. It is the one pin of the rows that the board pulls down.
* 53 and 52: the two lines of the HDMI display channel, each with 2.2 kOhm to 3.3 V.
* 56, 54, 55: the three inputs of the audio amplifier. 51 turns the amplifier on while high.
* 49: turns on the backlight of an LCD, with 27 kOhm to 3.3 V.
* 79: the data input of the colour LED, with 5.1 kOhm to ground.
* 15 to 20: the six LEDs.

## 4. The print on the bottom of version 3920

* In Sipeed's picture of the bottom of version 3920, eight numbers do not agree with the schematic. On the row `J5` the places 3, 17, and 18 read 75, 75, and 74 where the pins are 76, 72, and 71. On the row `J6` the places 1, 2, and 3 read 72, 73, and 76 where the pins are 73, 74, and 75, and the places 10 and 11 read 26 and 25 where the pins are 25 and 26. [src: wiki picture `tang_nano_20k_3920_bot.png`; schematic of version 3920]
* The pin picture of the wiki, which shows the side of the chips, agrees with the schematic at every place. [src: wiki picture `tang_nano_20k_pinlabel.png`; schematic]

## 5. Apio

* Apio 1.6.0 builds a design for this board with Yosys, nextpnr-himbaechel, and gowin_pack, and loads it with openFPGALoader. Its packages hold all four; `apio packages install` fetches them, about 2.6 GB. The name of the board is `sipeed-tang-nano-20k`. [src: `apio boards`; `apio packages list`, Apio 1.6.0 on macOS]
* Versions in the packages: Yosys 0.63, nextpnr 0.10, openFPGALoader 1.1.1. [src: the tools' own version lines]
* Apio wants every file of a project inside the directory of its project file. The Makefile of the target copies the project and the source files into `build/apio` and runs Apio there. [src: Apio 1.6.0 refuses a source path outside the project]
* Apio's command to load this board is `openFPGALoader -b tangnano20k -f`, and `-f` writes the flash. The `programmer-cmd` of our [apio.ini](../asc2-targets/tang-nano-20k/apio.ini) leaves `-f` out, so the design goes into the FPGA and is gone when the board loses power. [src: Apio's definition of the board; openFPGALoader's help for `-f`]
* `apio report` fails on our project with a division by zero. The sizes and the speeds are in `_build/default/hardware.pnr`, a JSON file that nextpnr writes. [src: Apio 1.6.0, 2026-11-28]

## 6. What the FPGA asked of the design

The chip is built from the files of its repository without a change. Three things are in the board's own files:

* A clock that a multiplexer chooses reaches the registers through logic unless it goes through a `BUFG`. Without one nextpnr reported hold violations on the clock of the chip. [src: nextpnr log of the first build, 2026-11-28]
* Yosys puts a table of the decoder into a block RAM and the page numbers of the TLB into RAM of the logic cells. The options `-nobram -nolutram` keep the chip in logic cells and registers, as on the shuttle. [src: Yosys log with and without the options, 2026-11-28]
* The delays of the pins need a clock near 200 MHz. The `rPLL` makes 199.8 MHz from the 27 MHz: times 37, divided by 5. [computed; src: [asc2.sv](../asc2-targets/tang-nano-20k/asc2.sv) of the target]

The result of the build of 2026-12-02 [src: `hardware.pnr`]:

* 9048 of 20736 LUT4, 2921 registers, 326 adder cells, 1 of 2 PLLs, 2 of 24 clock buffers, 23 pins. No block RAM and no RAM of the logic cells.
* The clock of the chip reaches 66 MHz after routing, and the board's suites pass with the bridge's clock at 37.5 MHz and at 50 MHz.
* nextpnr names no figure for the 199.8 MHz clock of the delays. Its registers are chains of three, each fed straight from the one before. [src: [pin_delay.sv](../asc2-targets/fpga-common/pin_delay.sv); nextpnr log: "Clock 'pll_clk' has no interior paths"]
* Three warnings, none an error: two wires of the keyboard and the clock pin from the bridge are not on dedicated routes.
