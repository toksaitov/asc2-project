FOLDER_VARIABLES=BUILD_DIR CHIP_DIR DE10_FILELIST DE10_QSF_FILELIST ROOT TB_DIR
include ../../folders.mk

PROJECT=asc2

QUARTUS_MAP=quartus_map
QUARTUS_FIT=quartus_fit
QUARTUS_ASM=quartus_asm
QUARTUS_STA=quartus_sta
QUARTUS_PGM=quartus_pgm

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
DE10_FILELIST=files.f
DE10_QSF_FILELIST=files.qsf
# The list is read here at once: an empty one would leave sed reading the
# terminal and a spaced one would split, so it is checked before it is used
$(call FOLDER_CHECK,DE10_FILELIST)
BOARD_SRCS=$(shell sed -e '/^[[:space:]]*$$/d' -e '/^[[:space:]]*\#/d' "$(DE10_FILELIST)" < /dev/null)
VERILOG_SRCS=$(BOARD_SRCS) $(CHIP_SRCS)

.PHONY: all
all: build

# The design for the FPGA. This needs Quartus and takes minutes.
.PHONY: build
build: $(BUILD_DIR)/$(PROJECT).sof

# Quartus makes a file for the flash of the board next to the one for JTAG.
# Nothing here loads it, and it is deleted so that nobody does by mistake.
$(BUILD_DIR)/$(PROJECT).sof: .stamp-fit
	$(QUARTUS_ASM) $(PROJECT)
	rm -f $(BUILD_DIR)/$(PROJECT).pof
	@touch $@

.stamp-fit: .stamp-map
	$(QUARTUS_FIT) $(PROJECT)
	$(QUARTUS_STA) $(PROJECT)
	@touch $@

.stamp-map: $(VERILOG_SRCS) $(DE10_FILELIST) $(DE10_QSF_FILELIST) $(PROJECT).qsf $(PROJECT).qpf $(PROJECT).sdc
	$(CHIP_CHECK)
	$(QUARTUS_MAP) $(PROJECT)
	@touch $@

# The list of the source files in the form that Quartus reads: those of
# `files.f`, then those of the chip
$(DE10_QSF_FILELIST): $(DE10_FILELIST) $(CHIP_INFO)
	$(CHIP_CHECK)
	@{ \
		printf "# Generated from \`files.f\` and the chip's info.yaml. Do not edit by hand.\n"; \
		for f in $(VERILOG_SRCS); do echo "set_global_assignment -name SYSTEMVERILOG_FILE $$f"; done; \
	} > $@

# Loads the design into the FPGA over JTAG. The design is gone when the
# board loses power. Nothing here writes the flash of the board.
.PHONY: upload
upload: $(BUILD_DIR)/$(PROJECT).sof
	$(QUARTUS_PGM) -c 'USB-Blaster [USB-0]' -m jtag -o "p;$(BUILD_DIR)/$(PROJECT).sof"

# Lint on a computer without Quartus
.PHONY: lint-local
lint-local:
	$(CHIP_CHECK)
	$(VERILATOR) --lint-only --timing --timescale 1ns/1ps -Wall --top-module $(PROJECT) tb/altpll.sv $(VERILOG_SRCS)

# The board's top module against a model of the Pico. The model and the
# steps of the test are the ones that every FPGA board shares (`../fpga-common/tb`).
TB_DIR=../fpga-common/tb
TB_SRCS=tb/asc2_tb.sv $(TB_DIR)/delay_watch.sv tb/altpll.sv

.PHONY: test
test: $(BUILD_DIR)/tb/Vasc2_tb
	$(BUILD_DIR)/tb/Vasc2_tb

$(BUILD_DIR)/tb/Vasc2_tb: $(TB_SRCS) $(TB_DIR)/bridge_tb.svh $(VERILOG_SRCS) $(DE10_FILELIST)
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)
	$(VERILATOR) --binary --timing --timescale 1ns/1ps -Wall -j 4 --top-module asc2_tb -Mdir $(BUILD_DIR)/tb -I$(TB_DIR) \
	  $(TB_SRCS) $(VERILOG_SRCS) > $(BUILD_DIR)/tb.log 2>&1 || { tail -20 $(BUILD_DIR)/tb.log; exit 1; }

.PHONY: clean
clean:
	rm -rf "$(BUILD_DIR)" db incremental_db
	rm -f *.rpt *.summary *.done *.smsg *.qws *.jdi *.pin *.sld
	rm -f .stamp-* $(DE10_QSF_FILELIST)

# A removal above puts BUILD_DIR before a "/": an empty one would make it a path from
# the root, and a space would split it, so each must be one word with no space around it
ifneq ($(words $(BUILD_DIR)),1)
$(error BUILD_DIR is empty or has a space, which a removal would turn into a path from the root or split: nothing was done)
endif
ifneq "$(BUILD_DIR)" "$(strip $(BUILD_DIR))"
$(error BUILD_DIR has a space around it, which a removal would split: nothing was done)
endif

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
