FOLDER_VARIABLES=BUILD_DIR BUS_DIR CHIP_DIR ROOT
include ../../folders.mk

VERILATOR=verilator
YOSYS=yosys
# The bus unit of the chip, from a clone of its repository beside this one (`../../chip.mk`)
ROOT=../..
# ROOT names the file read here, and CHIP_DIR and CHIP_INFO the chip and the
# info.yaml that file reads at once, so all three are checked before they are
# used, whatever the command line gave (the check above leaves a value with a
# "$" to the end)
$(call FOLDER_CHECK,ROOT)
include $(ROOT)/chip.mk
$(call FOLDER_CHECK,CHIP_DIR)
$(call FOLDER_CHECK,CHIP_INFO)
BUS_DIR=$(CHIP_DIR)/src
BUS_SRCS=$(CHIP_BUS_SRCS)
TB=asc_bus_tb.sv
BUILD_DIR=build

# The test bench uses delays, so Verilator builds it as a program of its own
VSIM=$(VERILATOR) --binary --timing --timescale 1ns/1ps -Wno-fatal -j 4 --top-module asc_bus_tb

# The chip waits 2**16 clocks for an answer. The short tests use 2**10, so
# that a fault is over quickly; the long ones use the width of the chip.
LONG_FLAGS=-GTO_BITS=16 -GN_CLEAN=5000 -GN_FAULT=700

.PHONY: all
all: lint sim tear mutants gates

.PHONY: long
long: sim-long gates-long

# Bounded proofs of the bus unit with SymbiYosys (`formal/`): every request
# ends, no state without a way out, the chip never drives the bus while
# the bridge may, and the bus is given up by the stated rule only. `SBY`
# names the program; the OSS CAD Suite has it. The second run shows that
# the runs which the proofs are about exist. Not a part of `make all`: the
# proofs take a long time.
SBY=sby
.PHONY: formal
formal:
	$(CHIP_CHECK)
	@mkdir -p $(BUILD_DIR)/formal
	cp formal/asc_bus.sby formal/asc_bus_formal.sv $(BUS_DIR)/asc_bus.sv $(BUILD_DIR)/formal
	echo asc_bus.sv >> $(BUILD_DIR)/formal/asc_bus.sby
	cd $(BUILD_DIR)/formal && $(SBY) -f asc_bus.sby prove > prove.log 2>&1 || { tail -30 prove.log; exit 1; }
	@tail -1 $(BUILD_DIR)/formal/prove.log
	cd $(BUILD_DIR)/formal && $(SBY) -f asc_bus.sby cover > cover.log 2>&1 || { tail -30 cover.log; exit 1; }
	@tail -1 $(BUILD_DIR)/formal/cover.log

.PHONY: lint
lint:
	$(CHIP_CHECK)
	$(VERILATOR) --lint-only -Wall --top-module asc_bus $(BUS_DIR)/asc_bus.sv
	$(VERILATOR) --lint-only -Wall --top-module asc_reset_filter $(BUS_DIR)/asc_reset_filter.sv
	$(VERILATOR) --lint-only -Wall --top-module asc_irq_filter $(BUS_DIR)/asc_irq_filter.sv

.PHONY: sim
sim:
	@mkdir -p $(BUILD_DIR)
	$(VSIM) -Mdir $(BUILD_DIR)/sim $(TB) $(BUS_SRCS) > $(BUILD_DIR)/sim.log 2>&1 || { tail -20 $(BUILD_DIR)/sim.log; exit 1; }
	$(BUILD_DIR)/sim/Vasc_bus_tb

.PHONY: sim-long
sim-long:
	@mkdir -p $(BUILD_DIR)
	$(VSIM) $(LONG_FLAGS) -Mdir $(BUILD_DIR)/sim-long $(TB) $(BUS_SRCS) > $(BUILD_DIR)/sim-long.log 2>&1 || { tail -20 $(BUILD_DIR)/sim-long.log; exit 1; }
	$(BUILD_DIR)/sim-long/Vasc_bus_tb

# The torn clock edge of the bench, on demand: a test input throws the
# state of the bus unit back to idle in the middle of a transaction
.PHONY: tear
tear:
	@mkdir -p $(BUILD_DIR)
	$(VSIM) +define+ASC_BUS_TEST_TEAR -Mdir $(BUILD_DIR)/tear $(TB) $(BUS_SRCS) > $(BUILD_DIR)/tear.log 2>&1 || { tail -20 $(BUILD_DIR)/tear.log; exit 1; }
	$(BUILD_DIR)/tear/Vasc_bus_tb

# Fourteen broken copies of the bus files. The test must fail on each one,
# which shows that it can see the fault that each protection is there for:
#   1. No filter on ACK: noise on the wire must cause link faults.
#   2. FRAME stays high during the quiet time: the RP2040 that watches
#      FRAME must fail.
#   3. No filter on IRQ: noise pulses must reach the CPU.
#   4. No check for a state thrown back to idle: the bus unit must hang,
#      which the time limit of the test catches.
#   5. No filter on the reset: a noise pulse must reset the chip.
#   6. Any settled change of ACK is an answer, also one to the level
#      that REQ does not have: an RP that sets ACK right around the start
#      of a request must make the bus unit run ahead of it.
#   7. The bus is never given up: the bus unit must go on sending headers
#      to an RP that takes not even their first byte.
#   8. A try that ends in a bad state does not start the count of deaf
#      tries again: a torn fourth try after three deaf ones must give the
#      bus up (run with the tear input).
#   9. A given-up bus still lets REQ change: a state register upset must
#      move a pin.
#  10. A state of the send while the RP owns the bus is no bad state: a
#      wrong bit in the state register must make the chip and the RP drive
#      the bytes at once.
#  11. BUS_OFF never rises: a given-up bus must leave the pin low.
#  12. Every fault in the wait for the first byte counts as a deaf try, a
#      bad state too: three deaf tries and a fourth that ends in a bad
#      state must give the bus up.
#  13. An answer takes the next byte to send also while the RP owns the
#      bus: the answer in the clock of a wrong owner bit must change the
#      byte that the chip drives next.
#  14. On a given-up bus a state that a wrong bit made opens a transaction,
#      and its quiet time ends it: a state register upset with no request
#      must end a transaction or change a register.
.PHONY: mutants
mutants:
	@mkdir -p $(BUILD_DIR)
	sed -e 's/ack_event  = ack_stable \&\& (ack_s0_q != ack_seen_q) \&\& (ack_s0_q == req_q);/ack_event  = (ack_s0_q != ack_seen_q) \&\& (ack_s0_q == req_q);/' $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant1_asc_bus.sv
	grep -q 'ack_event  = (ack_s0_q != ack_seen_q) && (ack_s0_q == req_q);' $(BUILD_DIR)/mutant1_asc_bus.sv
	$(VSIM) -Mdir $(BUILD_DIR)/mutant1 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant1_asc_bus.sv > $(BUILD_DIR)/mutant1.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant1.log; exit 1; }
	! $(BUILD_DIR)/mutant1/Vasc_bus_tb > $(BUILD_DIR)/mutant1.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant1.run | head -3
	sed -e 's/frame_q     <= !dead_q \&\& (state_d != S_IDLE) \&\& (state_d != S_QUIET);/frame_q     <= !dead_q \&\& (state_d != S_IDLE);/' $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant2_asc_bus.sv
	grep -q 'frame_q     <= !dead_q && (state_d != S_IDLE);' $(BUILD_DIR)/mutant2_asc_bus.sv
	$(VSIM) -Mdir $(BUILD_DIR)/mutant2 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant2_asc_bus.sv > $(BUILD_DIR)/mutant2.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant2.log; exit 1; }
	! timeout 600 $(BUILD_DIR)/mutant2/Vasc_bus_tb > $(BUILD_DIR)/mutant2.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant2.run | head -3 || tail -3 $(BUILD_DIR)/mutant2.run
	sed -e 's/if (sync_q == hist_q \&\& hist_q == hist2_q) begin/if (1'"'"'b1) begin/' $(BUS_DIR)/asc_irq_filter.sv > $(BUILD_DIR)/mutant3_asc_irq_filter.sv
	grep -q "if (1'b1) begin" $(BUILD_DIR)/mutant3_asc_irq_filter.sv
	$(VSIM) -Mdir $(BUILD_DIR)/mutant3 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUILD_DIR)/mutant3_asc_irq_filter.sv $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant3.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant3.log; exit 1; }
	! $(BUILD_DIR)/mutant3/Vasc_bus_tb > $(BUILD_DIR)/mutant3.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant3.run | head -3
	sed -e 's/                if (open_q) begin/                if (1'"'"'b0) begin/' $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant4_asc_bus.sv
	grep -q "                if (1'b0) begin" $(BUILD_DIR)/mutant4_asc_bus.sv
	$(VSIM) -Mdir $(BUILD_DIR)/mutant4 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant4_asc_bus.sv > $(BUILD_DIR)/mutant4.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant4.log; exit 1; }
	! $(BUILD_DIR)/mutant4/Vasc_bus_tb > $(BUILD_DIR)/mutant4.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant4.run | head -3
	sed -e 's/if (&{past_q, sync_q}) begin/if (sync_q) begin/' $(BUS_DIR)/asc_reset_filter.sv > $(BUILD_DIR)/mutant5_asc_reset_filter.sv
	grep -q "if (sync_q) begin" $(BUILD_DIR)/mutant5_asc_reset_filter.sv
	$(VSIM) -Mdir $(BUILD_DIR)/mutant5 $(TB) $(BUILD_DIR)/mutant5_asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant5.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant5.log; exit 1; }
	! $(BUILD_DIR)/mutant5/Vasc_bus_tb > $(BUILD_DIR)/mutant5.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant5.run | head -3
	sed -e 's/ack_event  = ack_stable \&\& (ack_s0_q != ack_seen_q) \&\& (ack_s0_q == req_q);/ack_event  = ack_stable \&\& (ack_s0_q != ack_seen_q);/' $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant6_asc_bus.sv
	grep -q 'ack_event  = ack_stable && (ack_s0_q != ack_seen_q);' $(BUILD_DIR)/mutant6_asc_bus.sv
	$(VSIM) -Mdir $(BUILD_DIR)/mutant6 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant6_asc_bus.sv > $(BUILD_DIR)/mutant6.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant6.log; exit 1; }
	! $(BUILD_DIR)/mutant6/Vasc_bus_tb > $(BUILD_DIR)/mutant6.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant6.run | head -3
	sed -e 's/if (deaf_q == 2'"'"'d3) begin/if (1'"'"'b0) begin/' $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant7_asc_bus.sv
	grep -q "if (1'b0) begin" $(BUILD_DIR)/mutant7_asc_bus.sv
	$(VSIM) -Mdir $(BUILD_DIR)/mutant7 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant7_asc_bus.sv > $(BUILD_DIR)/mutant7.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant7.log; exit 1; }
	! $(BUILD_DIR)/mutant7/Vasc_bus_tb > $(BUILD_DIR)/mutant7.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant7.run | head -3
	sed -e 's/if (fault_c) begin/if (fault_c \&\& why_c != 2'"'"'d3) begin/' $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant8_asc_bus.sv
	grep -q "if (fault_c && why_c != 2'd3) begin" $(BUILD_DIR)/mutant8_asc_bus.sv
	$(VSIM) +define+ASC_BUS_TEST_TEAR -Mdir $(BUILD_DIR)/mutant8 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant8_asc_bus.sv > $(BUILD_DIR)/mutant8.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant8.log; exit 1; }
	! $(BUILD_DIR)/mutant8/Vasc_bus_tb > $(BUILD_DIR)/mutant8.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant8.run | head -3
	sed -e 's/case ((dead_q \&\& state_q != S_QUIET) ? S_IDLE : state_q)/case (state_q)/' $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant9_asc_bus.sv
	test `grep -c "            case (state_q)" $(BUILD_DIR)/mutant9_asc_bus.sv` -eq 1
	$(VSIM) -Mdir $(BUILD_DIR)/mutant9 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant9_asc_bus.sv > $(BUILD_DIR)/mutant9.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant9.log; exit 1; }
	! $(BUILD_DIR)/mutant9/Vasc_bus_tb > $(BUILD_DIR)/mutant9.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant9.run | head -3
	sed -e "s/if (rp_owns_q \&\& (state_q == S_SEND_TOGGLE || state_q == S_SEND_WAIT)) begin/if (1'b0) begin/" $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant10_asc_bus.sv
	test `grep -c "rp_owns_q && (state_q == S_SEND_TOGGLE" $(BUILD_DIR)/mutant10_asc_bus.sv` -eq 0
	$(VSIM) -Mdir $(BUILD_DIR)/mutant10 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant10_asc_bus.sv > $(BUILD_DIR)/mutant10.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant10.log; exit 1; }
	! $(BUILD_DIR)/mutant10/Vasc_bus_tb > $(BUILD_DIR)/mutant10.run 2>&1
	grep -E "FAIL|Fatal" $(BUILD_DIR)/mutant10.run | head -3
	sed -e "s/        off       = dead_q;/        off       = 1'b0;/" $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant11_asc_bus.sv
	test `grep -c "off       = 1'b0;" $(BUILD_DIR)/mutant11_asc_bus.sv` -eq 1
	$(VSIM) -Mdir $(BUILD_DIR)/mutant11 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant11_asc_bus.sv > $(BUILD_DIR)/mutant11.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant11.log; exit 1; }
	! $(BUILD_DIR)/mutant11/Vasc_bus_tb > $(BUILD_DIR)/mutant11.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant11.run | head -3
	sed -e "s/if (why_c == 2'd1 \&\& state_q == S_SEND_WAIT \&\& tx_i_q == 4'd1) begin/if (state_q == S_SEND_WAIT \&\& tx_i_q == 4'd1) begin/" $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant12_asc_bus.sv
	test `grep -c "why_c == 2'd1 && state_q == S_SEND_WAIT" $(BUILD_DIR)/mutant12_asc_bus.sv` -eq 0
	$(VSIM) -Mdir $(BUILD_DIR)/mutant12 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant12_asc_bus.sv > $(BUILD_DIR)/mutant12.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant12.log; exit 1; }
	! $(BUILD_DIR)/mutant12/Vasc_bus_tb > $(BUILD_DIR)/mutant12.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant12.run | head -3
	sed -e "s/if (ack_event \&\& !rp_owns_q) begin/if (ack_event) begin/" $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant13_asc_bus.sv
	test `grep -c "if (ack_event && !rp_owns_q) begin" $(BUILD_DIR)/mutant13_asc_bus.sv` -eq 0
	$(VSIM) -Mdir $(BUILD_DIR)/mutant13 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant13_asc_bus.sv > $(BUILD_DIR)/mutant13.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant13.log; exit 1; }
	! $(BUILD_DIR)/mutant13/Vasc_bus_tb > $(BUILD_DIR)/mutant13.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant13.run | head -3
	sed -e "s/if ((state_q != S_IDLE \&\& !dead_q) || start) begin/if (state_q != S_IDLE || start) begin/" -e "s/if (timeout \&\& (!dead_q || open_q)) begin/if (timeout) begin/" $(BUS_DIR)/asc_bus.sv > $(BUILD_DIR)/mutant14_asc_bus.sv
	test `grep -c "!dead_q || open_q" $(BUILD_DIR)/mutant14_asc_bus.sv` -eq 0
	$(VSIM) -Mdir $(BUILD_DIR)/mutant14 $(TB) $(BUS_DIR)/asc_reset_filter.sv $(BUS_DIR)/asc_irq_filter.sv $(BUILD_DIR)/mutant14_asc_bus.sv > $(BUILD_DIR)/mutant14.log 2>&1 || { tail -20 $(BUILD_DIR)/mutant14.log; exit 1; }
	! $(BUILD_DIR)/mutant14/Vasc_bus_tb > $(BUILD_DIR)/mutant14.run 2>&1
	grep FAIL $(BUILD_DIR)/mutant14.run | head -3
	@echo "mutants: all fourteen noticed"

# The same test on the gates that Yosys makes from the three files (generic
# gates without delays). Yosys is the synthesis tool of the Tiny Tapeout flow.
define GATES_SCRIPT
read_verilog -sv $(BUS_DIR)/asc_reset_filter.sv
synth -top asc_reset_filter -flatten
write_verilog -noattr $(1)/asc_reset_filter.v
design -reset
read_verilog -sv $(BUS_DIR)/asc_irq_filter.sv
synth -top asc_irq_filter -flatten
write_verilog -noattr $(1)/asc_irq_filter.v
design -reset
read_verilog -sv $(BUS_DIR)/asc_bus.sv
chparam -set TO_BITS $(2) asc_bus
synth -top asc_bus -flatten
stat
write_verilog -noattr $(1)/asc_bus.v
endef
export GATES_SCRIPT_SHORT = $(call GATES_SCRIPT,$(BUILD_DIR)/gates,10)
export GATES_SCRIPT_LONG = $(call GATES_SCRIPT,$(BUILD_DIR)/gates-long,16)

.PHONY: gates
gates:
	@mkdir -p $(BUILD_DIR)/gates
	printf '%s\n' "$$GATES_SCRIPT_SHORT" > $(BUILD_DIR)/gates/synth.ys
	$(YOSYS) -q -l $(BUILD_DIR)/gates/synth.log $(BUILD_DIR)/gates/synth.ys > /dev/null || { tail -20 $(BUILD_DIR)/gates/synth.log; exit 1; }
	$(VSIM) +define+GATE_LEVEL -Mdir $(BUILD_DIR)/gates/sim $(TB) $(BUILD_DIR)/gates/asc_reset_filter.v $(BUILD_DIR)/gates/asc_irq_filter.v $(BUILD_DIR)/gates/asc_bus.v \
	  > $(BUILD_DIR)/gates/build.log 2>&1 || { tail -20 $(BUILD_DIR)/gates/build.log; exit 1; }
	$(BUILD_DIR)/gates/sim/Vasc_bus_tb

.PHONY: gates-long
gates-long:
	@mkdir -p $(BUILD_DIR)/gates-long
	printf '%s\n' "$$GATES_SCRIPT_LONG" > $(BUILD_DIR)/gates-long/synth.ys
	$(YOSYS) -q -l $(BUILD_DIR)/gates-long/synth.log $(BUILD_DIR)/gates-long/synth.ys > /dev/null || { tail -20 $(BUILD_DIR)/gates-long/synth.log; exit 1; }
	$(VSIM) +define+GATE_LEVEL $(LONG_FLAGS) -Mdir $(BUILD_DIR)/gates-long/sim $(TB) \
	  $(BUILD_DIR)/gates-long/asc_reset_filter.v $(BUILD_DIR)/gates-long/asc_irq_filter.v $(BUILD_DIR)/gates-long/asc_bus.v \
	  > $(BUILD_DIR)/gates-long/build.log 2>&1 || { tail -20 $(BUILD_DIR)/gates-long/build.log; exit 1; }
	$(BUILD_DIR)/gates-long/sim/Vasc_bus_tb

.PHONY: clean
clean:
	rm -rf "$(BUILD_DIR)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
