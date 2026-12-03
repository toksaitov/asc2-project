# The inference suite on the chip, included by the Makefile beside this one.
#
#   make nn   digits and digits_conv of ../../asc2-nn in both forms, step
#             by step against the emulator, then the two and the jobs of
#             `../nn/measure.c` on the chip's own time, and the clocks of
#             one unit of work of each, the call of the job alone
#             (`../nn/run.sh`)
#
# The programs are those of `make nn-images` in `..`, with the instruction
# cache on.

NN_DIR=$(TESTS_DIR)/build/nn
NN_EXPECTED=$(TESTS_DIR)/../asc2-nn/model/expected.txt
NN_CONV_EXPECTED=$(TESTS_DIR)/../asc2-nn/model/conv_expected.txt

.PHONY: nn
nn: $(TRACE) $(REFTRACE)
	@$(MAKE) -C $(TESTS_DIR) nn-images > $(BUILD_DIR)/nn.log 2>&1 || { tail -20 $(BUILD_DIR)/nn.log; exit 1; }
	@mkdir -p $(BUILD_DIR)/emu $(BUILD_DIR)/chip
	@for program in digits digits_conv; do \
		expected=$(NN_EXPECTED); \
		if [ $$program = digits_conv ]; then expected=$(NN_CONV_EXPECTED); fi; \
		for form in plain array; do \
			name=nn_$${program}_$$form; \
			image=$(NN_DIR)/$$form/$$program.bin; \
			args=""; \
			$(call RUN_IN_STEP,$(REFTRACE),$(TRACE),emu,chip); \
			if ! cmp -s $$expected $(BUILD_DIR)/chip/$$name.out; then \
				echo "FAILED: $$name (the output differs from $$expected)"; \
				exit 1; \
			fi; \
		done; \
	done
	@TRACE_MAX_CLOCKS=$(TRACE_MAX_CLOCKS) sh $(TESTS_DIR)/nn/run.sh chip $(abspath $(TRACE))
