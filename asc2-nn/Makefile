# Builds the int8 inference library and its tests, and checks them.
#
#   make       the layers in their plain form and their array form for
#              the machine, and in the plain form for this computer
#   make check the tests of the layers, as test/check.sh says
#
# The machine's objects come from clang at -O2, which `make` in
# ../asc2-llvm builds; a program is linked as a firmware image by the
# script `firmware.ld`, with the first instructions and the console of the
# C suite. This computer builds the plain form with `-fsigned-char`, so a
# `char` is signed there as on the machine.

FOLDER_VARIABLES=BUILD_DIR LLVM_DIR TESTS_C
include ../folders.mk

ASA=../asc2-assembler/asa
ELF2FW=../asc2-tools/elf2fw/asc_elf2fw
REFTRACE=../asc2-tools/reftrace/asc_reftrace
TESTS_C=../asc2-tests/c

LLVM_DIR=../asc2-llvm
CLANG=$(LLVM_DIR)/build/bin/clang --target=alm -O2 -ffreestanding
CLANG_RT=$(LLVM_DIR)/build/lib/clang/23/lib/alm/libclang_rt.builtins.a
# What a compile runs: the front end is in `libclang-cpp` and the code
# generator in `libLLVM`, which a rebuild of LLVM may change alone. Every
# object of the machine depends on them, so a new compiler builds it again.
COMPILER=$(LLVM_DIR)/build/bin/clang $(LLVM_DIR)/build/lib/libclang-cpp.so \
         $(LLVM_DIR)/build/lib/libLLVM.so
NN_CFLAGS=-std=c11 -Wall -Wextra -Werror -I. -I$(TESTS_C)
NN_LDFLAGS=-nostdlib -Wl,-T,$(LLVM_DIR)/test/link/firmware.ld

HOST_CC=cc
HOST_CFLAGS=-std=c11 -O2 -fsigned-char -Wall -Wextra -Werror -I. -I$(TESTS_C)

BUILD_DIR=build
HDRS=nn.h array.h
LAYERS=dense conv act pool argmax

# The layers in each form, and what a program of the machine or of this
# computer needs besides them
NN_PLAIN_OBJS=$(LAYERS:%=$(BUILD_DIR)/plain/%.o)
NN_ARRAY_OBJS=$(LAYERS:%=$(BUILD_DIR)/array/%.o)
NN_HOST_OBJS=$(LAYERS:%=$(BUILD_DIR)/host/%.o)
NN_START=$(BUILD_DIR)/start.o
NN_END=$(BUILD_DIR)/out.o $(BUILD_DIR)/console.o $(CLANG_RT)
NN_HOST_END=$(BUILD_DIR)/host/out.o $(BUILD_DIR)/host/host.o

TESTS=$(LAYERS:%=$(BUILD_DIR)/plain/test_%.bin) \
      $(LAYERS:%=$(BUILD_DIR)/array/test_%.bin) \
      $(LAYERS:%=$(BUILD_DIR)/host/test_%)

.PHONY: all
all: $(TESTS)

.PHONY: check
check: all
	sh test/check.sh

# The assembler, `elf2fw` and the emulator, by the make of the suites
.PHONY: tools
tools:
	$(MAKE) -s -C ../asc2-tests elf2fw $(ASA) $(REFTRACE)

# The compiler and its runtime library are built in their own directory
$(COMPILER) $(CLANG_RT):
	@echo "FAILED: $@ is not built; run make in $(LLVM_DIR) first"
	@exit 1

# The machine

$(BUILD_DIR)/start.o: $(TESTS_C)/start.s | tools
	@mkdir -p $(@D)
	$(ASA) -c $< $@

$(BUILD_DIR)/console.o: $(TESTS_C)/console.s | tools
	@mkdir -p $(@D)
	$(ASA) -c $< $@

$(BUILD_DIR)/out.o: $(TESTS_C)/out.c $(TESTS_C)/out.h $(COMPILER) | tools
	@mkdir -p $(@D)
	$(CLANG) $(NN_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/plain/%.o: %.c $(HDRS) $(COMPILER) | tools
	@mkdir -p $(@D)
	$(CLANG) $(NN_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/array/%.o: %.c $(HDRS) $(COMPILER) | tools
	@mkdir -p $(@D)
	$(CLANG) $(NN_CFLAGS) -DALM_ARRAY -c -o $@ $<

# A test is the same program in both forms; only the layers differ
$(BUILD_DIR)/plain/test_%.o: test/%.c test/test.h $(HDRS) $(COMPILER) | tools
	@mkdir -p $(@D)
	$(CLANG) $(NN_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/array/test_%.o: test/%.c test/test.h $(HDRS) $(COMPILER) | tools
	@mkdir -p $(@D)
	$(CLANG) $(NN_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/plain/test_%.elf: $(BUILD_DIR)/plain/test_%.o $(NN_PLAIN_OBJS) $(NN_START) $(NN_END)
	$(CLANG) $(NN_LDFLAGS) -o $@ $(NN_START) $< $(NN_PLAIN_OBJS) $(NN_END)

$(BUILD_DIR)/array/test_%.elf: $(BUILD_DIR)/array/test_%.o $(NN_ARRAY_OBJS) $(NN_START) $(NN_END)
	$(CLANG) $(NN_LDFLAGS) -o $@ $(NN_START) $< $(NN_ARRAY_OBJS) $(NN_END)

%.bin: %.elf
	$(ELF2FW) $< $@

# This computer

$(BUILD_DIR)/host/out.o: $(TESTS_C)/out.c $(TESTS_C)/out.h
	@mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/host/host.o: $(TESTS_C)/host.c $(TESTS_C)/out.h
	@mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/host/%.o: %.c $(HDRS)
	@mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/host/test_%: test/%.c test/test.h nn.h $(NN_HOST_OBJS) $(NN_HOST_END)
	$(HOST_CC) $(HOST_CFLAGS) -o $@ $< $(NN_HOST_OBJS) $(NN_HOST_END)

# keep the objects and images between the steps, for a look at a failure
.SECONDARY:

.PHONY: clean
clean:
	rm -rf "$(BUILD_DIR)"

-include digits/digits.mk

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
