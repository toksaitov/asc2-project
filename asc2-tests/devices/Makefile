FOLDER_VARIABLES=BUILD_DIR CHIP_DIR DEV_DIR ROOT
include ../../folders.mk

VERILATOR=verilator
# The timer and the receiver of the keyboard of the chip, from a clone of its repository beside this one (`../../chip.mk`)
ROOT=../..
# ROOT names the file read here, and CHIP_DIR and CHIP_INFO the chip and the
# info.yaml that file reads at once, so all three are checked before they are
# used, whatever the command line gave (the check above leaves a value with a
# "$" to the end)
$(call FOLDER_CHECK,ROOT)
include $(ROOT)/chip.mk
$(call FOLDER_CHECK,CHIP_DIR)
$(call FOLDER_CHECK,CHIP_INFO)
DEV_DIR=$(CHIP_DIR)/src
DEV_SRCS=$(DEV_DIR)/asc_pit.sv $(DEV_DIR)/asc_ps2.sv
TB=asc_devices_tb.sv
BUILD_DIR=build

# The test bench uses delays, so Verilator builds it as a program of its own
VSIM=$(VERILATOR) --binary --timing --timescale 1ns/1ps -Wno-fatal -j 4 --top-module asc_devices_tb

.PHONY: all
all: lint sim mutants

.PHONY: lint
lint:
	$(CHIP_CHECK)
	$(VERILATOR) --lint-only -Wall --top-module asc_pit $(DEV_DIR)/asc_pit.sv
	$(VERILATOR) --lint-only -Wall --top-module asc_ps2 $(DEV_DIR)/asc_ps2.sv

.PHONY: sim
sim:
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)
	$(VSIM) -Mdir $(BUILD_DIR)/sim $(TB) $(DEV_SRCS) > $(BUILD_DIR)/sim.log 2>&1 || { tail -20 $(BUILD_DIR)/sim.log; exit 1; }
	$(BUILD_DIR)/sim/Vasc_devices_tb

# Two broken copies of the files. The test must fail on each one, which
# shows that it can see the fault that each rule is there for:
#   1. The timer loads the old divisor when the high byte is written in
#      the clock of the tick: the next period must be the old one.
#   2. The receiver of the keyboard waits 128 ticks inside a byte and not
#      64: a broken frame must join the byte that follows it.
.PHONY: mutants
mutants:
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)
	sed -e 's/cnt_q <= write_high ? {io_wdata, div_q\[7:0\]} : div_q;/cnt_q <= div_q;/' $(DEV_DIR)/asc_pit.sv > $(BUILD_DIR)/mutant1_asc_pit.sv
	grep -q 'cnt_q <= div_q;' $(BUILD_DIR)/mutant1_asc_pit.sv
	$(VSIM) -Mdir $(BUILD_DIR)/mutant1 $(TB) $(BUILD_DIR)/mutant1_asc_pit.sv $(DEV_DIR)/asc_ps2.sv > $(BUILD_DIR)/mutant1.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant1.log; exit 1; }
	! $(BUILD_DIR)/mutant1/Vasc_devices_tb > $(BUILD_DIR)/mutant1.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant1.run | head -3
	sed -e 's/parameter int TO_BITS = 6/parameter int TO_BITS = 7/' $(DEV_DIR)/asc_ps2.sv > $(BUILD_DIR)/mutant2_asc_ps2.sv
	grep -q 'parameter int TO_BITS = 7' $(BUILD_DIR)/mutant2_asc_ps2.sv
	$(VSIM) -Mdir $(BUILD_DIR)/mutant2 $(TB) $(DEV_DIR)/asc_pit.sv $(BUILD_DIR)/mutant2_asc_ps2.sv > $(BUILD_DIR)/mutant2.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant2.log; exit 1; }
	! $(BUILD_DIR)/mutant2/Vasc_devices_tb > $(BUILD_DIR)/mutant2.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant2.run | head -3
	@echo "mutants: both noticed"

.PHONY: clean
clean:
	rm -rf "$(BUILD_DIR)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
