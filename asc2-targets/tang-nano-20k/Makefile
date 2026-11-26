PROJECT=asc2

APIO=apio
VERILATOR=verilator
BUILD_DIR=build

# The chip: a clone of its repository beside this one (`../../chip.mk`)
ROOT=../..
include $(ROOT)/chip.mk

# The modules of the board, then the files of the chip
TANG_FILELIST=files.f
BOARD_SRCS=$(shell sed -e '/^[[:space:]]*$$/d' -e '/^[[:space:]]*\#/d' $(TANG_FILELIST))
VERILOG_SRCS=$(BOARD_SRCS) $(CHIP_SRCS)

# The project that Apio builds: this directory's apio.ini and pins, and
# copies of the source files, all in one directory
APIO_DIR=$(BUILD_DIR)/apio
BITSTREAM=$(APIO_DIR)/_build/default/hardware.fs

.PHONY: all
all: build

# The design for the FPGA. This needs Apio and takes minutes.
.PHONY: build
build: $(BITSTREAM)

$(BITSTREAM): .stamp-project
	$(APIO) build -p $(APIO_DIR)
	@touch $@

.stamp-project: $(VERILOG_SRCS) $(TANG_FILELIST) apio.ini $(PROJECT).cst $(PROJECT).sdc
	$(CHIP_CHECK)
	rm -rf $(APIO_DIR)
	@mkdir -p $(APIO_DIR)
	cp apio.ini $(PROJECT).cst $(PROJECT).sdc $(VERILOG_SRCS) $(APIO_DIR)
	@touch $@

# Loads the design into the FPGA over the USB cable of the board. The
# design is gone when the board loses power. Nothing here writes the flash
# of the board (`apio.ini`).
.PHONY: upload
upload: $(BITSTREAM)
	$(APIO) upload -p $(APIO_DIR)

# Lint on a computer without Apio
.PHONY: lint-local
lint-local:
	$(CHIP_CHECK)
	$(VERILATOR) --lint-only --timing --timescale 1ns/1ps -Wall --top-module $(PROJECT) tb/gowin.sv $(VERILOG_SRCS)

# The board's top module against a model of the bridge. The model and the
# steps of the test are the ones that every FPGA board shares (`../fpga-common/tb`).
TB_DIR=../fpga-common/tb
TB_SRCS=tb/asc2_tb.sv $(TB_DIR)/delay_watch.sv tb/gowin.sv

.PHONY: test
test: $(BUILD_DIR)/tb/Vasc2_tb
	$(BUILD_DIR)/tb/Vasc2_tb

$(BUILD_DIR)/tb/Vasc2_tb: $(TB_SRCS) $(TB_DIR)/bridge_tb.svh $(VERILOG_SRCS) $(TANG_FILELIST)
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)
	$(VERILATOR) --binary --timing --timescale 1ns/1ps -Wall -j 4 --top-module asc2_tb -Mdir $(BUILD_DIR)/tb -I$(TB_DIR) \
	  $(TB_SRCS) $(VERILOG_SRCS) > $(BUILD_DIR)/tb.log 2>&1 || { tail -20 $(BUILD_DIR)/tb.log; exit 1; }

.PHONY: clean
clean:
	rm -rf $(BUILD_DIR)
	rm -f .stamp-*
