FOLDER_VARIABLES=BUILD_DIR
include ../../../folders.mk

CC=gcc
CFLAGS=-g -std=c11
BUILD_DIR=build

# The directory of clang and `ld.lld`, for the program with a long call
LLVM=$(abspath ../../../asc2-llvm/build/bin)

ASC_H=../../../asc2-emulated/asc.h
FLAT_H=../../linux/arch/alm/include/asm/flat.h

# The size of the stack that the check asks for, to find it in the header
CHECK_STACK=8192

.PHONY: all
all: alm-elf2flt

alm-elf2flt: alm-elf2flt.c $(ASC_H) $(FLAT_H)
	$(CC) $(CFLAGS) -o $@ $<

$(BUILD_DIR)/mkelf: test/mkelf.c test/prog.h $(ASC_H)
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $<

# The check compiles `asm/flat.h` of the kernel for this computer, with the
# two files of `test/include` in the place of the kernel's.
$(BUILD_DIR)/check: test/check.c test/prog.h $(ASC_H) $(FLAT_H) test/include/linux/uaccess.h test/include/asm/byteorder.h
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -I test/include -o $@ $<

# Turns the program of `test/prog.h` into a flat file, reads the file back,
# and loads it at two addresses. Then gives alm-elf2flt the programs that it
# must refuse: for each one it must name the reason and leave no file. Last,
# links a call through a thunk of `ld.lld` and finds the thunk relocated.
.PHONY: check
check: all $(BUILD_DIR)/mkelf $(BUILD_DIR)/check
	@rm -f $(BUILD_DIR)/good.flt
	@$(BUILD_DIR)/mkelf good $(BUILD_DIR)/good.elf
	@./alm-elf2flt -s $(CHECK_STACK) $(BUILD_DIR)/good.elf $(BUILD_DIR)/good.flt || { echo "FAILED: good (no flat file)"; exit 1; }
	@$(BUILD_DIR)/check $(BUILD_DIR)/good.flt $(CHECK_STACK)
	@sh test/refuse.sh $(BUILD_DIR) apart "has no .lih. of the same address right after it"
	@sh test/refuse.sh $(BUILD_DIR) zero "holds the address 0x00000000, which the kernel cannot relocate"
	@sh test/refuse.sh $(BUILD_DIR) stale "and their relocations give"
	@sh test/refuse.sh $(BUILD_DIR) norelocs "link it with --emit-relocs"
	@sh test/refuse.sh $(BUILD_DIR) object "is not a linked program for Alm"
	@sh test/longcall.sh $(BUILD_DIR) $(LLVM)

.PHONY: clean
clean:
	rm -rf alm-elf2flt alm-elf2flt.dSYM "$(BUILD_DIR)"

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
