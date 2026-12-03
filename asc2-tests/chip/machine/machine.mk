# The whole machine of the Tang Nano 20K with 8 MB, for the Makefile one
# level up: the chip, the FPGA's way into RAM, the controller of the SDRAM
# and a model of the SDRAM (asc_machine_top.sv), with asc_trace.cpp as the
# bridge. `make machine` runs `ram.s` and the kernel's sessions on it,
# compared step by step with `asc_reftrace_8m` as `make kernel-8m` compares
# the chip alone. The chip's requests on the bus, which the server sees,
# must be the emulator's, and the bridge's must be the emulator's that the
# server sends on (bridge_rows.awk). Then a word of the SDRAM is turned
# over under `ram.s`, and the run must part from the emulator's.
TANG_DIR=../../asc2-targets/tang-nano-20k
MACHINE=$(BUILD_DIR)/obj-machine/asc_machine
MACHINE_SRCS=machine/asc_machine_top.sv $(TANG_DIR)/asc_ram_bridge.sv $(TANG_DIR)/asc_ram_server.sv \
             $(TANG_DIR)/asc_ram_job.sv $(TANG_DIR)/asc_ram_copier.sv $(TANG_DIR)/asc_link_turns.sv \
             $(TANG_DIR)/asc_link_frames.sv $(TANG_DIR)/asc_ram_mover.sv $(TANG_DIR)/asc_sdram_arbiter.sv \
             $(TANG_DIR)/asc_sdram.sv $(TANG_DIR)/tb/sdram_model.sv
# The RAM that stays in a bridge of v1, below the FPGA's window:
# LOW_UNPAIRED of asc_link_turns.sv. The bridge's disk reaches no further.
MACHINE_LOW_BYTES=0x30000
# A request goes over two links, the chip's and the bridge's, and takes
# about 174 clocks; the tests of the kernel make 43 million of them, about
# 7500 million clocks, more than asc_trace.cpp gives a run by itself.
MACHINE_CLOCKS=20000000000

$(MACHINE): asc_trace.cpp machine/asc_machine.cpp machine/machine.mk $(MACHINE_SRCS) $(CHIP_SRCS) $(CHIP_INFO) \
            $(REFTRACE_DIR)/trace_common.h ../../asc2-emulated/asc.h
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)
	$(VERILATOR) --cc --exe --build -j 4 -Wall +define+ASC_TEST_TICK --top-module asc_machine_top --prefix Vchip \
	  --Mdir $(BUILD_DIR)/obj-machine \
	  -CFLAGS "-std=c++14 -O2 -I$(abspath $(REFTRACE_DIR)) -DRAM_SIZE=$(RAM_SIZE_8M) -DRP_DMA_SIZE=$(MACHINE_LOW_BYTES) -DRP_BEHIND_FPGA -DPROGRAM_NAME='\"asc_machine\"'" \
	  $(MACHINE_SRCS) $(CHIP_SRCS) asc_trace.cpp machine/asc_machine.cpp -o asc_machine \
	  > $(BUILD_DIR)/build-machine.log 2>&1 || { tail -20 $(BUILD_DIR)/build-machine.log; exit 1; }

# Runs `$$image` with `$$args` on `asc_reftrace_8m` and on the machine under
# the name `$$name`, with their outputs in `emu-machine` and `machine` of the
# build directory, and the bridge's requests on the bus in `$$name.bridge`.
# `$$plant` is ASC_PLANT of the machine, empty for none. Leaves in
# `$$differ` the kinds of output that differ.
define RUN_ON_MACHINE
	rm -f $(BUILD_DIR)/emu-machine/$$name.img $(BUILD_DIR)/machine/$$name.img; \
	{ $(REFTRACE_8M) -r -n $(PROGRAM_MAX_RETIRED) $$args -s $(BUILD_DIR)/emu-machine/$$name.img \
	    -o $(BUILD_DIR)/emu-machine/$$name.out -b $(BUILD_DIR)/emu-machine/$$name.bus $$image \
	    2> $(BUILD_DIR)/emu-machine/$$name.log; echo $$? > $(BUILD_DIR)/emu-machine/$$name.status; } \
	  | cksum > $(BUILD_DIR)/emu-machine/$$name.sum; \
	{ ASC_MACHINE_BUS=$(BUILD_DIR)/machine/$$name.bus ASC_PLANT=$$plant \
	  $(MACHINE) -r -n $(PROGRAM_MAX_RETIRED) -c $(MACHINE_CLOCKS) $$args -s $(BUILD_DIR)/machine/$$name.img \
	    -o $(BUILD_DIR)/machine/$$name.out -b $(BUILD_DIR)/machine/$$name.bridge $$image \
	    2> $(BUILD_DIR)/machine/$$name.log; echo $$? > $(BUILD_DIR)/machine/$$name.status; } \
	  | cksum > $(BUILD_DIR)/machine/$$name.sum; \
	awk -v low=`printf %08x $(MACHINE_LOW_BYTES)` -f machine/bridge_rows.awk $(BUILD_DIR)/emu-machine/$$name.bus \
	  > $(BUILD_DIR)/emu-machine/$$name.bridge; \
	kinds="status sum bus bridge out log"; \
	if [ -f $(BUILD_DIR)/emu-machine/$$name.img ]; then kinds="$$kinds img"; fi; \
	differ=""; \
	for kind in $$kinds; do \
		cmp -s $(BUILD_DIR)/emu-machine/$$name.$$kind $(BUILD_DIR)/machine/$$name.$$kind || differ="$$differ $$kind"; \
	done
endef

# After RUN_ON_MACHINE: the run passes when nothing differs and it ended
# with status 0. Its requests on the bus are counted in `$$name.trans` of
# `machine` and removed, as RUN_IN_STEP does.
define MACHINE_PASSED
	if [ -n "$$differ" ]; then \
		for kind in $$differ; do \
			echo "FAILED: $$name ($(BUILD_DIR)/machine/$$name.$$kind differs from $(BUILD_DIR)/emu-machine/$$name.$$kind)"; \
		done; \
		exit 1; \
	fi; \
	if [ "`cat $(BUILD_DIR)/machine/$$name.status`" != 0 ]; then \
		cat $(BUILD_DIR)/machine/$$name.log; \
		echo "FAILED: $$name (status `cat $(BUILD_DIR)/machine/$$name.status`)"; \
		exit 1; \
	fi; \
	echo $$((`wc -l < $(BUILD_DIR)/machine/$$name.bus` - 1)) > $(BUILD_DIR)/machine/$$name.trans; \
	rm -f $(BUILD_DIR)/emu-machine/$$name.bus $(BUILD_DIR)/emu-machine/$$name.bridge \
	  $(BUILD_DIR)/machine/$$name.bus $(BUILD_DIR)/machine/$$name.bridge; \
	echo "passed: $$name, `cat $(BUILD_DIR)/machine/$$name.trans` transactions"
endef

.PHONY: machine
machine: $(MACHINE) $(REFTRACE_8M) $(ASA) kernel-input
	@mkdir -p $(BUILD_DIR)/emu-machine $(BUILD_DIR)/machine
	@$(ASA) $(RAM_TEST) $(BUILD_DIR)/ram.bin > /dev/null
	@name=ram; image=$(BUILD_DIR)/ram.bin; args=""; plant=""; \
	$(call RUN_ON_MACHINE); \
	$(call MACHINE_PASSED); \
	if [ "`cat $(BUILD_DIR)/machine/ram.out`" != "ram 00800000" ]; then \
		echo "FAILED: ram (the machine prints '`cat $(BUILD_DIR)/machine/ram.out`')"; exit 1; fi
	@for session in $(KERNEL_SESSIONS); do \
		name=kernel_$$session; \
		image=$(KERNEL); \
		args="-d $(KERNEL_DISK) -i $(TESTS_DIR)/kernel/$$session.in"; \
		plant=""; \
		$(call RUN_ON_MACHINE); \
		$(call MACHINE_PASSED); \
	done
	@name=ram_plant; image=$(BUILD_DIR)/ram.bin; args=""; plant=0; \
	$(call RUN_ON_MACHINE); \
	if [ -z "$$differ" ]; then \
		echo "FAILED: ram_plant (a word of the SDRAM was turned over, and the machine ran as the emulator)"; exit 1; fi; \
	rm -f $(BUILD_DIR)/emu-machine/$$name.bus $(BUILD_DIR)/emu-machine/$$name.bridge \
	  $(BUILD_DIR)/machine/$$name.bus $(BUILD_DIR)/machine/$$name.bridge; \
	echo "noticed: ram_plant, a word of the SDRAM turned over (differ:$$differ)"
