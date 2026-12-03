ASC2 Targets
============

This directory groups the places where the Almurut II chip runs. The chip itself, its hardware description, has its own repository, [https://github.com/toksaitov/ttsky26e-almurut2](https://github.com/toksaitov/ttsky26e-almurut2), and the targets read it from a clone beside this repository, as [../chip.mk](../chip.mk) sets out.

* [tiny-tapeout/](tiny-tapeout): the checks of the chip for a Tiny Tapeout shuttle: lint, a test of the pins, the start on the demo board, the layout run, and the tests on its gates.
* [de10-lite/](de10-lite): the chip in the MAX 10 FPGA of a Terasic DE10-Lite board, beside a Raspberry Pi Pico that is its bridge. It runs the whole computer on the bench.
* [tang-nano-20k/](tang-nano-20k): the chip in the GW2AR-18 FPGA of a Sipeed Tang Nano 20K board, with the same wires to the bridge. It is built with Apio, on any computer, and runs the whole computer as well.
* [fpga-common/](fpga-common): what the two FPGA boards share: the chip with the wires to its bridge, the delays of its pins, and the test of a board's top module.

These directories hold the top modules of the boards, the tests, the Makefiles, and the project files of each target. See [../Readme.md](../Readme.md) for the repository-wide overview.
