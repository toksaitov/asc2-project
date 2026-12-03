# The two examples of the user mode, built for Alm and run by qemu-alm:
# hello.s with two raw system calls, linked by ld.lld alone, and hello.c
# with musl. `make run` runs both. The tools are those of asc2-llvm, and
# musl is the one of asc2-musl, which this Makefile builds when it is
# missing.

FOLDER_VARIABLES=BUILD PROJECT SYSROOT
include ../../folders.mk

PROJECT=$(abspath ../..)
LLVM=$(PROJECT)/asc2-llvm/build/bin/
SYSROOT=$(PROJECT)/asc2-musl/build/sysroot
RTLIB=$(LLVM)../lib/clang/23/lib/alm/libclang_rt.builtins.a
QEMU=../build/obj/qemu-alm
BUILD=build

CC=$(LLVM)clang --target=alm
LD=$(LLVM)ld.lld
CRT=$(SYSROOT)/lib/crt1.o $(SYSROOT)/lib/crti.o
LIBS=-L$(SYSROOT)/lib -lc $(RTLIB) $(SYSROOT)/lib/crtn.o

.PHONY: all run clean
all: $(BUILD)/hello-asm $(BUILD)/hello-c

$(BUILD)/hello-asm.o: hello.s
	mkdir -p $(BUILD)
	$(CC) -c -o $@ hello.s

$(BUILD)/hello-asm: $(BUILD)/hello-asm.o
	$(LD) -static --image-base=0x00400000 -o $@ $(BUILD)/hello-asm.o

$(SYSROOT)/lib/libc.a:
	$(MAKE) -C $(PROJECT)/asc2-musl

$(BUILD)/hello-c.o: hello.c $(SYSROOT)/lib/libc.a
	mkdir -p $(BUILD)
	$(CC) -O2 -nostdinc -isystem $(SYSROOT)/include -c -o $@ hello.c

$(BUILD)/hello-c: $(BUILD)/hello-c.o
	$(LD) -static --image-base=0x00400000 -o $@ $(CRT) $(BUILD)/hello-c.o $(LIBS)

run: all
	$(QEMU) $(BUILD)/hello-asm
	$(QEMU) $(BUILD)/hello-c

clean:
	rm -rf "$(BUILD)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
