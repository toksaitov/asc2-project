What Every FPGA Board Shares
============================

This directory contains the modules and the test that every FPGA board with the Almurut II chip uses. A board's own directory adds its top module, its pins, and its build; everything else comes from here and from the chip's repository.

## Layout

* [bridge_wires.sv](bridge_wires.sv): the chip with the wires to its bridge. It holds the Tiny Tapeout top module unchanged, the delays of its pins, and the guard of the bus. The top module of a board gives it the pins of the board, a clock for the chip, and a 200 MHz clock for the delays.
* [pin_delay.sv](pin_delay.sv): the delay of a Tiny Tapeout board for the pins of the chip, 10 to 15 ns each way.
* [tb/bridge_tb.svh](tb/bridge_tb.svh): the test of a board's top module against a small model of the bridge, in seven steps. The test of a board includes it and adds the board's own clock, switches or keys, and LEDs.
* [tb/delay_watch.sv](tb/delay_watch.sv): a watcher that measures the delay of one pin in the test.

The boards are [../de10-lite/](../de10-lite) and [../tang-nano-20k/](../tang-nano-20k). The file list of a board (`files.f`) names the two modules of this directory after the board's own.
