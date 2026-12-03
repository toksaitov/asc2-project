# The modules of the 8 MB build of the board: its top module, the chip's
# wires with the way into RAM, the way into RAM (asc_ram_bridge.sv and the
# modules in it), the SDRAM controller, the keys, and the delays that every
# FPGA board shares. The Makefile adds the files of the chip after them.
asc2_8m.sv
bridge_wires_8m.sv
asc_ram_bridge.sv
asc_ram_server.sv
asc_ram_job.sv
asc_ram_copier.sv
asc_link_turns.sv
asc_link_frames.sv
asc_ram_mover.sv
asc_sdram_arbiter.sv
asc_sdram.sv
key_toggle.sv
../fpga-common/pin_delay.sv
