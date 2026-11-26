# The modules of the board: its top module, its keys, and the two that
# every FPGA board here shares. The Makefile adds the files of the chip
# after them, in the order of the chip's info.yaml (`../../chip.mk`).
asc2.sv
key_toggle.sv
../fpga-common/bridge_wires.sv
../fpga-common/pin_delay.sv
