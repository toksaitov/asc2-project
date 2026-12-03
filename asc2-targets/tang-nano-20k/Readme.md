Almurut II on the Tang Nano 20K
===============================

This directory contains the Apio project that puts the Almurut II chip into the GW2AR-18 FPGA of a Sipeed Tang Nano 20K board. On it ASC2, the whole computer, runs Linux with the MMU in the 8 MB of RAM in the package of the FPGA. The FPGA holds the Tiny Tapeout top module unchanged, and a Raspberry Pi Pico or another RP2040 or RP2350 board on jumper wires does the work of the microcontroller of a Tiny Tapeout board: it gives the clock and the reset and serves memory and devices over the bus. The wires and the firmware of the bridge are the ones of the [DE10-Lite](../de10-lite), and the build needs only Apio, which runs on macOS, Linux, and Windows. On 2026-11-29 the board suite of [../../asc2-tests/](../../asc2-tests/) passed on this board with an RP2350-Tiny as the bridge: all 49 checks and 75.6 million requests on the bus, none broken off and none repeated, with the clock from the bridge and the delays on. The suite passed in the same way with the clock of the chip at 25, 30, and 37.5 MHz.

## Layout

* [asc2.sv](asc2.sv): the top module of the board. It gives the pins of the board, its clocks, its keys, and its LEDs to [../fpga-common/bridge_wires.sv](../fpga-common/bridge_wires.sv), which holds the chip, the delays of its pins, and the guard of the bus. Its header comment lists every wire to the bridge.
* [key_toggle.sv](key_toggle.sv): a key of the board in the place of a slide switch. Each press turns a choice over.
* [files.f](files.f): the two modules of the board, and the two that every FPGA board shares ([../fpga-common/](../fpga-common)). The Makefile adds the files of the chip after them, in the order of the chip's [ttsky26e-almurut2/info.yaml](https://github.com/toksaitov/ttsky26e-almurut2/blob/main/info.yaml).
* [asc2.cst](asc2.cst), [asc2.sdc](asc2.sdc), [apio.ini](apio.ini): the pins, the clocks, and the Apio project. The Makefile copies them and the source files into `build/apio` and runs Apio there, as Apio wants every file of a project in one directory tree.
* [tb/asc2_tb.sv](tb/asc2_tb.sv): a test of the top module against a small model of the bridge, with models of the two parts of the FPGA that the top module names ([tb/gowin.sv](tb/gowin.sv)). The model of the bridge and the steps of the test are the ones that every FPGA board shares ([../fpga-common/tb/](../fpga-common/tb)).
* [asc_ram_server.sv](asc_ram_server.sv): the RAM server, which answers the chip's requests for RAM from the SDRAM of the board and gives the others to the job, which forwards them to the bridge ([RAM Server](#ram-server)).
* [asc_sdram.sv](asc_sdram.sv): the controller of the SDRAM in the package of the FPGA. Its first comment gives the timing and the pins and where they come from.
* [asc2_8m.sv](asc2_8m.sv), [bridge_wires_8m.sv](bridge_wires_8m.sv), [files-8m.f](files-8m.f), [apio-8m.ini](apio-8m.ini): the build with 8 MB of RAM, whose top module puts the way into RAM, with the RAM server in it, between the chip and the wires ([How the Bridge Reaches RAM](#how-the-bridge-reaches-ram)), and [tb/asc2_8m_tb.sv](tb/asc2_8m_tb.sv), its test.
* [asc_ram_bridge.sv](asc_ram_bridge.sv): the bridge's way into the SDRAM in the 8 MB build, the FPGA's side between the chip, the bridge and the SDRAM; its header draws how the parts below join. [asc_ram_job.sv](asc_ram_job.sv) forwards the chip's request to the bridge and brings a picture's words with it, [asc_ram_copier.sv](asc_ram_copier.sv) carries out the bridge's copy orders, [asc_link_turns.sv](asc_link_turns.sv) pairs and gives the two turns on the board's link, [asc_link_frames.sv](asc_link_frames.sv) sends one transaction at a time on it, [asc_ram_mover.sv](asc_ram_mover.sv) reads and writes the SDRAM for the copier and the pictures, and [asc_sdram_arbiter.sv](asc_sdram_arbiter.sv) shares the SDRAM between the mover and the RAM server.
* [Makefile](Makefile): the build, the upload, lint, and the test.

The chip itself, with its top module, is in its own repository, [https://github.com/toksaitov/ttsky26e-almurut2](https://github.com/toksaitov/ttsky26e-almurut2), and the Makefile reads it from a clone beside this repository ([../../chip.mk](../../chip.mk)). The firmware of the bridge is in [../../asc2-bridge/](../../asc2-bridge/).

## What the Board Adds to the Chip

* The clock of the chip is chosen by the key `S1`. After the FPGA has taken the design it is the clock wire from the bridge, as on a Tiny Tapeout board, where the microcontroller of the board gives the clock. A press of `S1` changes it to the 27 MHz clock of the board divided by 2, 13.5 MHz, and the next press changes it back.
* The key `S2` turns off the delays of a Tiny Tapeout board between the pins and the chip, and the next press turns them on again. With them every input of the chip but its clock and every output comes 10 to 15 ns later, as through the pads and the multiplexer of a Tiny Tapeout chip, for which Tiny Tapeout names up to about 10 ns each way ([../../asc2-kb/tt-io.md](../../asc2-kb/tt-io.md)). After the FPGA has taken the design they are on.
* A press of either key counts only while the bridge holds the chip in reset, so neither choice changes under a running chip.
* `STOP` has one source, a wire from the bridge. The monitor of the bridge uses it for its commands `stop` and `step`. The board has no third key for it.
* The two lines of the keyboard and the two inputs of the debug port have pull-ups: without their wires the chip sees a keyboard that sends nothing and a debug port whose clock never rises. The reset has a pull-down on the board: without its wire the chip stays in reset and drives nothing.
* A guard on the bus, the same as on the DE10-Lite. The bridge raises one more wire while it drives the eight wires of the bus, and the FPGA keeps its drivers off during that time.
* The LEDs show the wires: `LED0` the clock is the bridge's, `LED1` the delays are on, `LED2` the reset, `LED3` `STOP`, `LED4` `ACK`, `LED5` `REQ`.
* The chip is built of logic cells and registers only, as on the shuttle ([apio.ini](apio.ini)). It takes 44 % of the logic cells of the FPGA: 9048 of 20736, with 2921 registers.

## Wires

The board has two rows of 20 pins, which Sipeed's schematic names `J5` and `J6`. `J5` is the row whose pin next to the USB socket is the 5 V of the board. The place of a pin in its row is counted from the USB socket. With the side of the chips up and the USB socket to the left, `J5` is the far row, beside the key `S2`, and `J6` the near one, beside the key `S1`. The numbers that the board prints beside its pins are the pins of the FPGA; on the first boards (version 3920) eight of them are printed wrong, so count the places.

```text
J6
place 1   2   3  4     5   6  7  8   9   10    11  12  13  14  15 16 17 18 19    20
FPGA  73  74  75 85    77  15 16 27  28  25    26  29  30  31  17 20 19 18 3.3 V GND
wire  D0  D1  -  KBD   CLK -  -  D2  D3  DEBUG RST D4  D5  D6  -  -  -  -  -     GND
                 CLOCK                   CLOCK
Pico  GP2 GP3    GP16  GP1       GP4 GP5 GP18  GP0 GP6 GP7 GP8                   GND
```

```text
J5
place 1   2   3  4    5   6    7    8    9  10   11 12 13 14 15  16    17     18     19    20
FPGA  5 V GND 76 80   42  41   56   54   51 48   55 49 86 79 GND 3.3 V 72     71     53    52
wire  -   -   -  KBD  D7  REQ  IRQ  STOP -  ACK  -  -  -  -  GND -     BRIDGE CHIP   DEBUG DEBUG
                 DATA                                                  DRIVES DRIVES DATA  DATA
                                                                                     IN    OUT
Pico             GP17 GP9 GP10 GP12 GP13    GP11             GND       GP14   GP15   GP19  GP20
```

That is 21 wires and two grounds, each a plain jumper wire without a resistor. The 5 V pin and the two 3.3 V pins of the board take no wire: a wire of the bridge on one of them can destroy a pin of the bridge. The grounds are on the last pin of `J6` and on place 15 of `J5`. The ground beside the 5 V pin takes none of these wires and is free for the ground leg of a push button.

The bridge is the firmware of [../../asc2-bridge/](../../asc2-bridge/) without a change: the bench build for a Pico, whose pins the two tables name, or the one for a Waveshare RP2350-Tiny ([../../asc2-bridge/Readme.md](../../asc2-bridge/Readme.md)). On an RP2350-Tiny the keyboard and the debug port are one pin higher than on a Pico: GP17 and GP18 for the keyboard, and GP19, GP20, and GP21 for the debug port.

Each wire has its pin for a reason, from Sipeed's schematic of the board (versions 3921 and 3923):

* The clock is on a clock pin of the FPGA (77). Its neighbours in the row carry a wire that seldom changes and no wire at all: on the DE10-Lite a clock wire beside the wires of the bus picked up edges from them.
* The reset is on the one pin that the board pulls down (26, with 5.1 kohm). Until the bridge drives it, the chip is in reset and the FPGA drives no wire of the bus.
* The two lines of the keyboard are on the two pins that the board pulls up with 10 kohm (85 and 80), which also go to the slot of the memory card.
* The eight wires of the bus, `REQ`, `ACK`, and the two wires of the guard are on pins that go nowhere else (71 to 74) or only to the socket of the LCD (27 to 31, 41, 42, 48).
* `IRQ` and `STOP` (56 and 54) are also inputs of the audio amplifier of the board, which the FPGA keeps off by a low level on pin 51.
* The three wires of the debug port (25, 53, 52) also go to the HDMI socket through resistors.

So the slot of the memory card, the socket of the LCD, and the HDMI socket stay empty. Twelve pins take no wire: three that the USB debugger of the board also uses (75, 76, 86), the six of the LEDs, the one of the colour LED (79), the one of the backlight of an LCD (49), and one of the amplifier (55), beside its pin 51.

## RAM Server

The GW2AR-18 holds 8 MB of SDRAM in its package, 64 Mbit as 4 banks of 2048 rows of 256 columns of 32 bits. The RAM server puts the chip's RAM there. It sits inside the FPGA between the chip's bus pins, behind their delays, and the pins of the board. It answers itself every request whose address is in its part of RAM, the register of the amount of RAM and the two test registers, and gives every other request, for the RAM that stays in the bridge, the boot ROM, the devices, the disk and the high page, to the job, [asc_ram_job.sv](asc_ram_job.sv), which forwards it to the bridge in the protocol of [../../asc2-kb/bus-protocol-v1.md](../../asc2-kb/bus-protocol-v1.md). The chip and its side of the protocol do not change, and no wire is added: the bridge sees the same 21 wires.

### Two Links

The FPGA has two links and runs both, and the SDRAM, on the 27 MHz clock of the board. Each strobe that comes from the other clock passes two flip-flops first, and a byte is read only after its strobe has changed, as the protocol allows: the sender sets the byte a clock before it toggles.

* Toward the chip the server is the bridge. It takes the header, the address and the data, and answers with `STAT` and the read data, toggling `ACK`. Its ports are plain: the chip's `REQ`, `FRAME` and `uio` outputs in, and `ACK`, the `uio` inputs and the enable of the server's drivers on them out. The server reads the chip's `uio` outputs only after a change of `REQ`, as the bridge does, and takes no enable from the chip.
* Toward the bridge the FPGA is the chip. [asc_link_frames.sv](asc_link_frames.sv) sends a header, the address and the data, toggling `REQ`, and takes `STAT` and the read data, for the job's forwards and the FPGA's own transactions alike, with its own `SEQ`, and checks each `STAT` as the chip does; its waits are in [How the Bridge Reaches RAM](#how-the-bridge-reaches-ram). It drives the board's eight bus wires only while the bridge does not raise `BRIDGE DRIVES`, and raises `CHIP DRIVES` while it drives them, so the guard of the bus stays as it is.

### A Request of the Chip

The server resolves the address of a request as the bridge does. A `NEXT` request with no valid fetch before it gets `BAD_NEXT`. A `NEXT` request takes the address after the last fetch, and after each fetch, forwarded ones included, the server keeps the next address and whether it is valid, as `bus_access` in [../../asc2-emulated/asc.h](../../asc2-emulated/asc.h) does.

* An address from `LOW_BYTES` up to 8 MB, the size of RAM, is the server's: `LOW_BYTES` is 176 KB when the FPGA has paired with the bridge and 192 KB when it has not. A read takes one word from the SDRAM and gives the chip the bytes it asked for; a write of one, two or four bytes writes them with the byte masks of the SDRAM. The answer is `OK`, as the bridge gives for RAM: RAM has no protection and may be fetched from.
* Any other address goes to the bridge whole. The job sends the chip's header with the link's own `SEQ`, gives the chip the bridge's code with the chip's `SEQ`, and gives no answer at all when the bridge does not answer, so the chip sees a broken link as it does today. A `NEXT` fetch keeps `NEXT` only when the bridge's own idea of the next address is the same as the server's, that is when the last fetch also went to the bridge; otherwise it goes with its address. That happens only when a run of fetches leaves the end of RAM.
* The server keeps its last answer. A request with the `SEQ` of the last one is the chip's retry and gets the same answer without a second access, so a read that has an effect, such as one of the keyboard, happens once.
* A forward goes on when the chip gives up a try, and the chip's retry takes its answer. A new request cancels it, and its answer, if it comes, is dropped.
* The server answers the register of the amount of RAM and the two test registers in kernel mode only; a fetch from them, or an access in user mode, gets `PROTECTION`, as from the bridge.
* When `FRAME` falls in the middle of a request, the server lets go of the bus wires, makes `ACK` equal to `REQ` and waits for a header, as the bridge does. While the chip's reset is low, the FPGA forgets its state and holds `ACK` toward the chip and `REQ` toward the bridge low, as the chip and the bridge both do in reset.

The SDRAM is set up once, when the FPGA takes its design, and it is refreshed through every reset of the chip.

### How the Bridge Reaches RAM

The bridge reaches RAM in three cases: it puts the data section of the program at 0x1000 at every reset of the chip, the disk copies its sectors between flash and RAM, and a blit reads a picture from RAM. Its monitor also reads and writes RAM. The 8 MB build, [asc2_8m.sv](asc2_8m.sv) with [bridge_wires_8m.sv](bridge_wires_8m.sv), joins the way into RAM, [asc_ram_bridge.sv](asc_ram_bridge.sv), and [asc_sdram.sv](asc_sdram.sv) at the chip's bus, and splits RAM at `LOW_BYTES`. The RAM below it stays in the bridge, and the server forwards a request for it, so what the bridge writes into RAM itself and what it reads is what the chip sees. The RAM from `LOW_BYTES` up to 8 MB is the SDRAM. The server answers a read of the register of the amount of RAM with 8 MB, so the chip sees 8 MB of RAM whatever the bridge has.

The FPGA is the only master of the board's link: the bridge answers and never asks, as on the chip's own link. Besides the chip's forwards, the FPGA makes transactions of its own, which bit 1 of the header marks and which every request of the chip carries as 0. With them it pairs with the bridge, reads the bridge's orders, and moves words between the SDRAM and two stages in the bridge's RAM, in blocks of up to 64 words. The chip sees none of them: the server answers the chip's requests for the SDRAM meanwhile, and a forward of the chip and a transaction of the FPGA's own take turns on the link.

* Pairing. When the bridge lets the chip out of reset, the FPGA writes the pairing word to the bridge's place `OWN_PAIR`: 0xA5010080, a mark, the version 1, and the size of RAM in units of 64 KB. A bridge with the 8 MB mode answers `OK`, and the two are paired until the chip's next reset: `LOW_BYTES` is 0x2C000, 176 KB, and the bridge reaches the rest of RAM through the FPGA. The server holds the chip's first request until pairing has ended.
* The fallback. A bridge without the 8 MB mode has no register at `OWN_PAIR` and answers `ERROR`, and the FPGA stays unpaired until the chip's next reset: `LOW_BYTES` is 0x30000, the 192 KB of that bridge, the FPGA waits for each answer as long as such a bridge may take, and the bridge never reaches the SDRAM. A program's data, a disk's buffer and a picture must then lie below 0x30000. A bridge with the 8 MB mode that sees a request of the chip before any of the FPGA's own works unpaired in the same way, beside the design of `make build` or another board; the RP2040's build of that mode holds the chip in reset instead, since it keeps only 176 KB.
* The disk and the monitor. The bridge posts a copy order, one at a time: a run of words in RAM, its place in the copy stage of 4 KB, and the direction. The FPGA reads the order every 8192 board clocks, 303 us, while it has none to do, checks that the run lies in the SDRAM and in the stage, moves it between the two in blocks, and writes `OWN_DONE` once the whole run has moved and its last write to the SDRAM is done. The part of a disk's buffer below `LOW_BYTES` the bridge copies itself. An order that has not ended 2^23 board clocks, 311 ms, after its posting has failed, and the disk's command ends with an error.
* Pictures. When a blit's picture lies in the SDRAM, whole or in part, the bridge answers the chip's forward with `STAGE`, a code of `STAT` that only the FPGA sees. If the picture's first word, which holds its width and height, lies in the SDRAM, `STAGE` names it, and the FPGA moves it into the bridge's picture stage. The FPGA then reads which of the picture's words lie in the SDRAM, moves them into the stage, and sends the chip's request again, and the bridge draws from its RAM and the stage and answers the chip. The chip waits for that answer at most 65535 of its clocks, 1311 us at 50 MHz; the largest picture, 128 by 64, takes at most 689 us on the board: 8612 of the chip's clocks at 12.5 MHz, 25275 at 37.5 MHz and 33950 at 50 MHz.
* The link's timing. Paired, the FPGA waits for each `ACK` at most 64 board clocks, 2.4 us, and for `STAT` at most 256 board clocks after a transaction of its own and 4480 after a forward of the chip: the bridge's longest service with room for the synchronizers. The design takes a handshake as 32 board clocks at most and the bridge's longest service of its own transaction as 128; on the board the bridge's `stat` gives its longest service of an own transaction as 2 us, 54 board clocks, and of a forward as 135 us, 3645 board clocks. When a wait runs out, the FPGA lets go of the bytes, waits until the bridge has given the transaction up and set `ACK` to the level of `REQ`, and sends the transaction again. A forward that the chip has given up for a new request is retired with `OWN_RETIRE` before the next forward goes, so the bridge never answers a new request from its copy of an old one.
* The reset. Every fall of the reset clears the FPGA's side of the link, its orders and its pictures, and the bridge drops its own at the same reset.

The server also answers itself the two test registers that act on the chip's next accesses, `RP_LOSE_ADDR` (0xFF0030) and `RP_FLIP_ADDR` (0xFF0084) of [../../asc2-emulated/asc.h](../../asc2-emulated/asc.h), since only it sees every access. `asc_reftrace_8m` in [../../asc2-tools/reftrace/](../../asc2-tools/reftrace/) is the machine of the paired build in the emulator, and `asc_reftrace_tang` the machine of the unpaired one: 8 MB of RAM, of which the disk reaches the 192 KB at the bottom. The bridge's side of all this is in [../../asc2-bridge/Readme.md](../../asc2-bridge/Readme.md).

### Checking the Server

```bash
make -f tb/ram_server.mk
```

The command runs two tests and seven planted faults:

* [tb/sdram_model.sv](tb/sdram_model.sv) is a model of the SDRAM that keeps the words and checks the rules of the part on every command: the set-up after power, the refresh interval, the delays between commands, and the clock in which the read data come.
* [tb/asc_sdram_tb.sv](tb/asc_sdram_tb.sv) runs the controller against it with 30000 reads and writes of one, two and four bytes and compares every word.
* [tb/asc_ram_server_tb.sv](tb/asc_ram_server_tb.sv) puts the chip's own bus unit on a 20 MHz clock in front of the server, the controller and the model, through the arbiter, with a stand-in for the job: pairing that ends a while after the reset, reads and writes of RAM, fetches with `NEXT` across the end of RAM, requests for the bridge, answers of the bridge that come after the chip gives up, a bridge that never answers, and the register of the amount of RAM in kernel and in user mode. `server-test-low` runs it again with the RAM below 192 KB in the bridge.
* [tb/ram_server.mk](tb/ram_server.mk) also plants faults in copies of the controller and the server, and checks that each one fails: a missed refresh, a wrong column, read data a clock early, a command too soon after a refresh, no kept answer for a retry, a wrong `NEXT` address, and an answer before pairing has ended.

The whole chain of the 8 MB build, the chip, the way into RAM and the controller with the model of the SDRAM, is checked by `make test-8m` ([Checking](#checking)), against a model of a bridge without the 8 MB mode, which answers the pairing with `ERROR`.

### What to Check Against Gowin's and Sipeed's Documents

The controller's timing and pins come from Gowin's documents of the GW2AR series and from a generic 64 Mbit SDR SDRAM of speed grade -7. Sipeed's own examples of the board, the controller in `nestang/src/sdram.v` of sipeed/TangNano-20K-example ([https://github.com/sipeed/TangNano-20K-example](https://github.com/sipeed/TangNano-20K-example)) and its top module `nestang/src/nes_tang20k.v`, agree with these:

* The organisation: 64 Mbit as 4 banks of 2048 rows of 256 columns of 32 bits, with the word address split as bank [20:19], row [18:8], column [7:0], and `O_sdram_addr` of 11 bits.
* The names of the ten pin groups, which the synthesis tool ties to the die's SDRAM by name: `O_sdram_clk`, `O_sdram_cke`, `O_sdram_cs_n`, `O_sdram_ras_n`, `O_sdram_cas_n`, `O_sdram_wen_n`, `O_sdram_ba[1:0]`, `O_sdram_addr[10:0]`, `O_sdram_dqm[3:0]` and `IO_sdram_dq[31:0]`. Sipeed's constraints file has no line for them.
* The clock of the part shifted by 180 degrees from the controller's, which the inverse of the 27 MHz clock is.
* CKE high and CS low from power on, 200 us of rest before the first command, and 4096 refreshes in 64 ms, one every 15 us or less.
* The mode register `11'b000_0010_0000`: CAS latency 2, sequential bursts of one word. Sipeed runs latency 2 up to 66.7 MHz.
* tWR and tMRD two clocks; tRP and tRCD 15 ns and tRC 60 ns at most, below the controller's 20 ns and 70 ns.
* DQM one bit per byte, high to mask a byte of a write.

Two facts are left for Gowin's datasheet of the GW2AR series (DS226) before the board run: the lowest clock the embedded part allows, since 27 MHz is far below the examples' 54 MHz, and its tRAS and tRFC, which the examples do not state; the controller assumes 42 ns and 70 ns.

## Checking

```bash
make lint-local
make test
```

`make lint-local` runs Verilator's lint with `-Wall` on the board's modules and the chip. `make test` runs the seven steps that every FPGA board shares ([../fpga-common/tb/bridge_tb.svh](../fpga-common/tb/bridge_tb.svh)) with each of the two clocks, and then the same again without the delays: a program of three instructions over the shared wires, the reset, `STOP`, a step of one instruction as the bridge makes it, the guard, the wires of the keyboard, the wires of the debug port, and the LEDs. It presses the two keys as a hand does, and checks that a press outside the reset changes nothing. Both need Verilator 5 and no Apio.

```bash
make lint-8m
make test-8m
```

They do the same for the 8 MB build, with a model of the SDRAM on its pins. The program of the steps writes into the RAM that stays in the bridge, so every request of the chip goes through the server to the model of the bridge.

On the board, `make board-tang-8m` in [../../asc2-tests/](../../asc2-tests/) runs the kernel's sessions, its showcase and tour and `board/time8m.s` on this build with the bridge paired, each against the console of `asc_reftrace_8m`, and `make board-tang-8m-linux` there runs Linux with and without the MMU; each passes at 37.5 MHz, the bridge's clock after power-up, and at 50 MHz, with no request broken off or repeated. In simulation, `make machine` in [../../asc2-tests/chip/](../../asc2-tests/chip/) runs the kernel's sessions on the chip, this build's way into RAM and a model of the SDRAM, step by step against `asc_reftrace_8m`, with a bridge of v1, which leaves the FPGA unpaired.

## Building and Loading

The build needs Apio 1.6 ([https://fpgawars.github.io/apio/docs](https://fpgawars.github.io/apio/docs)) with its packages, GNU Make, and a shell:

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

For the bridge's test of the wires, `PLANT=1` builds and loads a design whose wire D3 of the bus is held low, as a short to ground would hold it ([../fpga-common/bridge_wires.sv](../fpga-common/bridge_wires.sv)). It holds it only while the bridge does not drive the bus, as the bridge's wire BRIDGE DRIVES tells. That wire goes straight to the enable of D3, with no clock between, and the bridge raises it in the same step that turns its outputs on, so the bus traffic of the bridge drives against D3 only while the change passes through the FPGA. The bridge's test of the wires finds D3 low with the pull-up and stops there, so it does not drive D3 against this wire. It is a project of its own, in `build/apio-plant`, so the normal design in `build/apio` stays as it is, and `make upload` loads that one again:

```bash
make build PLANT=1
make upload PLANT=1
```

With it the bridge keeps the chip in reset and names D3 on its console when the host opens the port ([../../asc2-bridge/Readme.md](../../asc2-bridge/Readme.md)).

The 8 MB build has a target of its own, and Apio loads it from its directory with the command of [apio-8m.ini](apio-8m.ini), which also leaves the flash alone:

```bash
make build-8m
apio upload -p build/apio-8m
```

`make build-8m` makes `build/apio-8m/_build/default/hardware.fs`. Linux with the MMU runs on it from a disk in the flash of an RP2350-Tiny. `make board-disk` in [../../asc2-tests/linux-mmu/](../../asc2-tests/linux-mmu/) writes the disk and prints its number of sectors of 4 KB, and refuses a disk of more than 920. The bridge's firmware is built with that number, as [../../asc2-bridge/Readme.md](../../asc2-bridge/Readme.md) says:

```bash
make -C ../../asc2-tests/linux-mmu board-disk
SECS=$(( $(wc -c < ../../asc2-tests/linux-mmu/build/board-disk.img) / 4096 ))
cmake -S ../../asc2-bridge/firmware -B ../../asc2-bridge/firmware/build-tiny -DPICO_SDK_PATH=$HOME/pico/pico-sdk -DPICO_BOARD=waveshare_rp2350_tiny -DDISK_SECS=$SECS
make -C ../../asc2-bridge/firmware/build-tiny
```

The bridge pairs with this build when its firmware has the 8 MB mode. The build for an RP2350-Tiny above has it. A Pico needs the build with `-DBRIDGE_WINDOW=0x2C000`, which keeps 176 KB of RAM in the RP2040 and holds the chip in reset beside an FPGA that does not pair ([../../asc2-bridge/Readme.md](../../asc2-bridge/Readme.md)). Firmware without the 8 MB mode works with this build unpaired, with the RAM below 0x30000 in the bridge.

The 8 MB build takes 10177 of the 20736 logic cells, with 4519 registers and 2 of the 46 blocks of RAM, which hold the mover's buffer and write queue. After routing, the clock of the board reaches 66 MHz and the clock of the chip 53 MHz. `make pnr-8m` gives these figures without Apio: it runs the steps of `apio build` for [apio-8m.ini](apio-8m.ini) with Yosys and nextpnr of the OSS CAD Suite ([https://github.com/YosysHQ/oss-cad-suite-build](https://github.com/YosysHQ/oss-cad-suite-build)) on the PATH, here its release of 2026-12-01, and leaves the report of nextpnr in `build/pnr-8m/report.log`.

After routing, the clock of the chip reaches 66 MHz in the report of nextpnr, `build/apio/_build/default/hardware.pnr`, and the board's suites pass with the bridge's clock at 37.5 MHz and at 50 MHz. The report names no figure for the 199.8 MHz clock of the delays, whose registers follow one another directly. `apio report` fails on this project in Apio 1.6.0 with a division by zero, so the Makefile has no target for it.
