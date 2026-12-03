FOLDER_VARIABLES=APIO_8M_DIR APIO_DIR BUILD_DIR CHIP_DIR PNR_8M_DIR ROOT TANG_8M_FILELIST TANG_FILELIST TB_DIR
include ../../folders.mk

PROJECT=asc2

APIO=apio
VERILATOR=verilator
BUILD_DIR=build

# The chip: a clone of its repository beside this one (`../../chip.mk`)
ROOT=../..
# ROOT names the file read here, and CHIP_DIR and CHIP_INFO the chip and the
# info.yaml that file reads at once, so all three are checked before they are
# used, whatever the command line gave (the check above leaves a value with a
# "$" to the end)
$(call FOLDER_CHECK,ROOT)
include $(ROOT)/chip.mk
$(call FOLDER_CHECK,CHIP_DIR)
$(call FOLDER_CHECK,CHIP_INFO)

# The modules of the board, then the files of the chip
TANG_FILELIST=files.f
# The list is read here at once: an empty one would leave sed reading the
# terminal and a spaced one would split, so it is checked before it is used
$(call FOLDER_CHECK,TANG_FILELIST)
BOARD_SRCS=$(shell sed -e '/^[[:space:]]*$$/d' -e '/^[[:space:]]*\#/d' "$(TANG_FILELIST)" < /dev/null)
VERILOG_SRCS=$(BOARD_SRCS) $(CHIP_SRCS)

# `make build PLANT=1` and `make upload PLANT=1` build and load the design
# with the macro ASC_PLANT_WIRE, which holds the wire D3 of the bus low for
# the bridge's test of the wires (../fpga-common/bridge_wires.sv). It is a
# project of its own, in build/apio-plant, and its copy of bridge_wires.sv
# begins with the `define of the macro.
PLANT=
PLANT_SUFFIX=$(if $(filter 1,$(PLANT)),-plant)

# The project that Apio builds: this directory's apio.ini and pins, and
# copies of the source files, all in one directory
APIO_DIR=$(BUILD_DIR)/apio$(PLANT_SUFFIX)
BITSTREAM=$(APIO_DIR)/_build/default/hardware.fs
PROJECT_STAMP=.stamp-project$(PLANT_SUFFIX)

.PHONY: all
all: build

# The design for the FPGA. This needs Apio and takes minutes.
.PHONY: build
build: $(BITSTREAM)

$(BITSTREAM): $(PROJECT_STAMP)
	$(APIO) build -p $(APIO_DIR)
	@touch $@

$(PROJECT_STAMP): $(VERILOG_SRCS) $(TANG_FILELIST) apio.ini $(PROJECT).cst $(PROJECT).sdc
	$(CHIP_CHECK)
	rm -rf "$(APIO_DIR)"
	@mkdir -p $(APIO_DIR)
	cp apio.ini $(PROJECT).cst $(PROJECT).sdc $(VERILOG_SRCS) $(APIO_DIR)
ifeq ($(PLANT),1)
	{ echo '`define ASC_PLANT_WIRE'; cat ../fpga-common/bridge_wires.sv; } > $(APIO_DIR)/bridge_wires.sv
endif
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
	rm -rf "$(BUILD_DIR)"
	rm -f .stamp-*

# The 8 MB build: the RAM server and the SDRAM of the package between the
# chip and the bridge (asc2_8m.sv). Built in build/apio-8m from apio-8m.ini.
TANG_8M_FILELIST=files-8m.f
# The list is read here at once: an empty one would leave sed reading the
# terminal and a spaced one would split, so it is checked before it is used
$(call FOLDER_CHECK,TANG_8M_FILELIST)
BOARD_8M_SRCS=$(shell sed -e '/^[[:space:]]*$$/d' -e '/^[[:space:]]*\#/d' "$(TANG_8M_FILELIST)" < /dev/null)
VERILOG_8M_SRCS=$(BOARD_8M_SRCS) $(CHIP_SRCS)
APIO_8M_DIR=$(BUILD_DIR)/apio-8m
BITSTREAM_8M=$(APIO_8M_DIR)/_build/default/hardware.fs

.PHONY: build-8m
build-8m: $(BITSTREAM_8M)

$(BITSTREAM_8M): .stamp-project-8m
	$(APIO) build -p $(APIO_8M_DIR)
	@touch $@

.stamp-project-8m: $(VERILOG_8M_SRCS) $(TANG_8M_FILELIST) apio-8m.ini $(PROJECT).cst $(PROJECT).sdc
	$(CHIP_CHECK)
	rm -rf "$(APIO_8M_DIR)"
	@mkdir -p $(APIO_8M_DIR)
	cp $(PROJECT).cst $(PROJECT).sdc $(VERILOG_8M_SRCS) $(APIO_8M_DIR)
	cp apio-8m.ini $(APIO_8M_DIR)/apio.ini
	@touch $@

# The place and route of the 8 MB build without Apio, with Yosys and
# nextpnr from the OSS CAD Suite on the PATH: the steps that `apio build`
# runs for apio-8m.ini, with its options, up to the routed design. It shows
# that the design fits the FPGA and meets its clocks, and prints nextpnr's
# figures for the cells it uses and for each clock after routing; the whole
# report is build/pnr-8m/report.log.
YOSYS=yosys
NEXTPNR=nextpnr-himbaechel
PNR_8M_DIR=$(BUILD_DIR)/pnr-8m

.PHONY: pnr-8m
pnr-8m: $(VERILOG_8M_SRCS) $(TANG_8M_FILELIST) $(PROJECT).cst $(PROJECT).sdc
	$(CHIP_CHECK)
	@mkdir -p $(PNR_8M_DIR)
	$(YOSYS) -q -l $(PNR_8M_DIR)/synth.log -p "synth_gowin -top asc2_8m -nobram -nolutram -json $(PNR_8M_DIR)/hardware.json" \
	  $(VERILOG_8M_SRCS)
	$(NEXTPNR) --device GW2AR-LV18QN88C8/I7 --vopt family=GW2A-18C --vopt cst=$(PROJECT).cst \
	  --json $(PNR_8M_DIR)/hardware.json --write $(PNR_8M_DIR)/hardware.pnr.json \
	  --freq 27 --sdc $(PROJECT).sdc > $(PNR_8M_DIR)/report.log 2>&1 || { tail -20 $(PNR_8M_DIR)/report.log; exit 1; }
	@sed -n '/Device utilisation/,/^$$/p' $(PNR_8M_DIR)/report.log | grep -v ' 0/'
	@sed -n '/Routing complete/,$$p' $(PNR_8M_DIR)/report.log | grep 'Max frequency'

.PHONY: lint-8m
lint-8m:
	$(CHIP_CHECK)
	$(VERILATOR) --lint-only --timing --timescale 1ns/1ps -Wall --top-module asc2_8m tb/gowin.sv $(VERILOG_8M_SRCS)

TB_8M_SRCS=tb/asc2_8m_tb.sv tb/sdram_model.sv $(TB_DIR)/delay_watch.sv tb/gowin.sv

.PHONY: test-8m
test-8m: $(BUILD_DIR)/tb-8m/Vasc2_8m_tb
	$(BUILD_DIR)/tb-8m/Vasc2_8m_tb

$(BUILD_DIR)/tb-8m/Vasc2_8m_tb: $(TB_8M_SRCS) tb/bridge_8m_tb.svh $(VERILOG_8M_SRCS) $(TANG_8M_FILELIST)
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)
	$(VERILATOR) --binary --timing --timescale 1ns/1ps -Wall -j 4 --top-module asc2_8m_tb -Mdir $(BUILD_DIR)/tb-8m -I$(TB_DIR) -Itb \
	  $(TB_8M_SRCS) $(VERILOG_8M_SRCS) > $(BUILD_DIR)/tb-8m.log 2>&1 || { tail -20 $(BUILD_DIR)/tb-8m.log; exit 1; }

# The removals above put BUILD_DIR before a "/" (through APIO_DIR and APIO_8M_DIR): an empty one would make
# them paths from the root, and a space would split them, so it must be one word
# with no space around it
ifneq ($(words $(BUILD_DIR)),1)
$(error BUILD_DIR is empty or has a space, which a removal would turn into a path from the root or split: nothing was done)
endif
ifneq "$(BUILD_DIR)" "$(strip $(BUILD_DIR))"
$(error BUILD_DIR has a space around it, which a removal would split: nothing was done)
endif

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
