# The tests of the RAM server and of the SDRAM controller. Run from the
# directory of the board: make -f tb/ram_server.mk
#
# sdram-test: the SDRAM controller against the model of the part.
# sdram-faults: four faults planted in copies of the controller that the
# test must notice: a refresh missed every other time, a wrong column, read
# data taken a clock early, and a command too soon after a refresh.
# server-test: the chip's bus unit against the server, the arbiter, the
# controller and the model, with a stand-in for the job.
# server-faults: three faults planted in copies of the server: a retry of
# the chip that starts a second forward, a NEXT fetch that reads the word
# it read before, and a request answered before pairing has ended.

FOLDER_VARIABLES=BUILD_DIR CHIP_DIR
include ../../folders.mk

VERILATOR=verilator
BUILD_DIR=build/ram_server
CHIP_DIR?=../../../ttsky26e-almurut2
VFLAGS=--binary --timing --timescale 1ns/1ps -Wall -j 4 --top-module asc_sdram_tb
TB_SRCS=tb/asc_sdram_tb.sv tb/sdram_model.sv

FAULT_refresh=s/refresh_q <= 12'(REFRESH_CYCLES);/refresh_q <= 12'(2 * REFRESH_CYCLES);/
FAULT_column=s/addr_q <= {3'b000, col_q};/addr_q <= {3'b000, col_q ^ 8'h04};/
FAULT_latency=s/delay_q <= 16'(CL);/delay_q <= 16'(CL - 1);/
FAULT_trfc=s/16'(T_RFC - 1)/16'(T_RFC - 2)/
FAULTS=refresh column latency trfc

.PHONY: all
all: sdram-test sdram-faults server-test server-test-low server-faults

.PHONY: sdram-test
sdram-test: $(BUILD_DIR)/good/Vasc_sdram_tb
	$< > $(BUILD_DIR)/good.log 2>&1 || { tail -8 $(BUILD_DIR)/good.log; exit 1; }
	@grep -e 'asc_sdram_tb:' $(BUILD_DIR)/good.log

$(BUILD_DIR)/good/Vasc_sdram_tb: asc_sdram.sv $(TB_SRCS)
	@mkdir -p $(BUILD_DIR)
	$(VERILATOR) $(VFLAGS) -Mdir $(BUILD_DIR)/good asc_sdram.sv $(TB_SRCS) > $(BUILD_DIR)/good-build.log 2>&1 \
	  || { tail -20 $(BUILD_DIR)/good-build.log; exit 1; }

# Each fault: the planted line must be in the copy, and the test must fail
.PHONY: sdram-faults
sdram-faults: $(foreach f,$(FAULTS),sdram-fault-$(f))

sdram-fault-%: asc_sdram.sv $(TB_SRCS)
	@mkdir -p $(BUILD_DIR)/$*
	sed -e "$(FAULT_$*)" asc_sdram.sv > $(BUILD_DIR)/$*/asc_sdram.sv
	@! cmp -s asc_sdram.sv $(BUILD_DIR)/$*/asc_sdram.sv || { echo "fault $*: not planted"; exit 1; }
	$(VERILATOR) $(VFLAGS) -Mdir $(BUILD_DIR)/$* $(BUILD_DIR)/$*/asc_sdram.sv $(TB_SRCS) > $(BUILD_DIR)/$*-build.log 2>&1 \
	  || { tail -20 $(BUILD_DIR)/$*-build.log; exit 1; }
	@if $(BUILD_DIR)/$*/Vasc_sdram_tb > $(BUILD_DIR)/$*.log 2>&1; then \
	  echo "fault $*: NOT noticed"; exit 1; fi
	@echo "fault $*: noticed: $$(grep -m 1 -e 'sdram_model:' -e 'asc_sdram_tb:' $(BUILD_DIR)/$*.log)"

SERVER_SRCS=tb/asc_ram_server_tb.sv asc_ram_server.sv asc_sdram_arbiter.sv asc_sdram.sv tb/sdram_model.sv $(CHIP_DIR)/src/asc_bus.sv

.PHONY: server-test
server-test: $(BUILD_DIR)/server/Vasc_ram_server_tb
	$< > $(BUILD_DIR)/server.log 2>&1 || { tail -8 $(BUILD_DIR)/server.log; exit 1; }
	@grep -e 'asc_ram_server_tb:' $(BUILD_DIR)/server.log

$(BUILD_DIR)/server/Vasc_ram_server_tb: $(SERVER_SRCS)
	@mkdir -p $(BUILD_DIR)
	$(VERILATOR) --binary --timing --timescale 1ns/1ps -Wall -j 4 --top-module asc_ram_server_tb -Mdir $(BUILD_DIR)/server \
	  $(SERVER_SRCS) > $(BUILD_DIR)/server-build.log 2>&1 || { tail -20 $(BUILD_DIR)/server-build.log; exit 1; }

# The same with the low 192 KB of RAM left to the bridge, as the 8 MB build
# of the board has it (asc2_8m.sv)
.PHONY: server-test-low
server-test-low: $(BUILD_DIR)/server-low/Vasc_ram_server_tb
	$< > $(BUILD_DIR)/server-low.log 2>&1 || { tail -8 $(BUILD_DIR)/server-low.log; exit 1; }
	@grep -e 'asc_ram_server_tb:' $(BUILD_DIR)/server-low.log

$(BUILD_DIR)/server-low/Vasc_ram_server_tb: $(SERVER_SRCS)
	@mkdir -p $(BUILD_DIR)
	$(VERILATOR) --binary --timing --timescale 1ns/1ps -Wall -j 4 --top-module asc_ram_server_tb -GLOW_BYTES=196608 -Mdir $(BUILD_DIR)/server-low \
	  $(SERVER_SRCS) > $(BUILD_DIR)/server-low-build.log 2>&1 || { tail -20 $(BUILD_DIR)/server-low-build.log; exit 1; }

SERVER_FAULT_retry=s/!(same \&\& (kept_q || job_q))/!(same \&\& kept_q)/
SERVER_FAULT_next=s/fetch_next_q <= cur_eaddr_q + 32'd4;/fetch_next_q <= cur_eaddr_q;/
SERVER_FAULT_pairing=s/ \&\& paired_done;/ \&\& (paired_done || 1'b1);/
SERVER_FAULTS=retry next pairing

.PHONY: server-faults
server-faults: $(foreach f,$(SERVER_FAULTS),server-fault-$(f))

server-fault-%: $(SERVER_SRCS)
	@mkdir -p $(BUILD_DIR)/server-$*
	sed -e "$(SERVER_FAULT_$*)" asc_ram_server.sv > $(BUILD_DIR)/server-$*/asc_ram_server.sv
	@! cmp -s asc_ram_server.sv $(BUILD_DIR)/server-$*/asc_ram_server.sv || { echo "server fault $*: not planted"; exit 1; }
	$(VERILATOR) --binary --timing --timescale 1ns/1ps -Wall -j 4 --top-module asc_ram_server_tb -Mdir $(BUILD_DIR)/server-$* \
	  $(filter-out asc_ram_server.sv,$(SERVER_SRCS)) $(BUILD_DIR)/server-$*/asc_ram_server.sv > $(BUILD_DIR)/server-$*-build.log 2>&1 \
	  || { tail -20 $(BUILD_DIR)/server-$*-build.log; exit 1; }
	@if $(BUILD_DIR)/server-$*/Vasc_ram_server_tb > $(BUILD_DIR)/server-$*.log 2>&1; then \
	  echo "server fault $*: NOT noticed"; exit 1; fi
	@echo "server fault $*: noticed: $$(grep -m 1 -e 'asc_ram_server_tb:' $(BUILD_DIR)/server-$*.log)"

.PHONY: clean
clean:
	rm -rf "$(BUILD_DIR)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
