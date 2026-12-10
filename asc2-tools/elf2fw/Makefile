FOLDER_VARIABLES=BUILD_DIR TCC_DIR
include ../../folders.mk

CC=gcc
CFLAGS=-g -std=c11
TCC_DIR=../../asc2-tcc
TCC=$(TCC_DIR)/build/tcc
BUILD_DIR=build

# The amount of RAM of the second converter: 8 MB, all that fits below the boot ROM
RAM_SIZE_8M=0x800000

# The addresses of a firmware image: the text in the boot ROM, the data in RAM
LDFLAGS=-nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000

.PHONY: all
all: asc_elf2fw asc_elf2fw_8m

asc_elf2fw: asc_elf2fw.c ../../asc2-emulated/asc.h ../../asc2-emulated/firmware_elf.h
	$(CC) $(CFLAGS) -o $@ $<

asc_elf2fw_8m: asc_elf2fw.c ../../asc2-emulated/asc.h ../../asc2-emulated/firmware_elf.h
	$(CC) $(CFLAGS) -DRAM_SIZE=$(RAM_SIZE_8M) -DPROGRAM_NAME='"asc_elf2fw_8m"' -o $@ $<

.PHONY: tcc
tcc:
	$(MAKE) -C $(TCC_DIR) all

# Converts `bss.c`, a program with 1 MB of variables: the converter for
# 192 KB of RAM must refuse it and write no image, and the one for 8 MB must
# take it.
.PHONY: check
check: all tcc
	@mkdir -p $(BUILD_DIR)
	@rm -f $(BUILD_DIR)/bss.bin $(BUILD_DIR)/bss_8m.bin
	@$(TCC) $(LDFLAGS) -o $(BUILD_DIR)/bss.elf bss.c
	@./asc_elf2fw $(BUILD_DIR)/bss.elf $(BUILD_DIR)/bss.bin 2> $(BUILD_DIR)/bss.log; \
	status=$$?; \
	if [ $$status -eq 0 ] || [ -e $(BUILD_DIR)/bss.bin ] || ! grep -q "the data takes 1048576 bytes" $(BUILD_DIR)/bss.log; then \
		cat $(BUILD_DIR)/bss.log; \
		echo "FAILED: bss on asc_elf2fw (status $$status, expected a refusal for the size of the data)"; \
		exit 1; \
	fi; \
	echo "passed: bss on asc_elf2fw (refused: $$(cat $(BUILD_DIR)/bss.log))"
	@./asc_elf2fw_8m $(BUILD_DIR)/bss.elf $(BUILD_DIR)/bss_8m.bin; \
	status=$$?; \
	if [ $$status -ne 0 ] || [ ! -s $(BUILD_DIR)/bss_8m.bin ]; then \
		echo "FAILED: bss on asc_elf2fw_8m (status $$status, expected an image)"; \
		exit 1; \
	fi; \
	echo "passed: bss on asc_elf2fw_8m (an image of $$(wc -c < $(BUILD_DIR)/bss_8m.bin) bytes)"

.PHONY: clean
clean:
	rm -rf asc_elf2fw asc_elf2fw.dSYM asc_elf2fw_8m asc_elf2fw_8m.dSYM "$(BUILD_DIR)"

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
