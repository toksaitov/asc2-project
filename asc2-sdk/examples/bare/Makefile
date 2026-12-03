# The first programs for the bare machine, with no system under them:
# hello.s in assembly, and hello.c in C, built by each of the three
# compilers. Each becomes an image, the file that the machine starts from.
#
#     make          builds the four images
#     make run      runs each image and prints what it has printed
#     make clean    removes what make has built
#
# `asc hello-s.bin` shows an image on the screen of the machine, in the
# terminal: type something, and leave with ctrl+c.

# The SDK's files for the bare machine: the first instructions of a C
# program, `start.o`, the routine that prints a byte, `console.o`, and the
# addresses of the code and the data for a linker, `firmware.ld`
BARE=../../alm/bare

.PHONY: all
all: hello-s.bin hello-tcc.bin hello-clang.bin hello-gcc.bin

# The assembler makes an image of one file by itself
hello-s.bin: hello.s
	asa hello.s hello-s.bin

# TinyCC: the two addresses are options of its linker, and its library with
# the division of 64-bit numbers is `tcc1`
hello-tcc.bin: hello.c
	alm-tcc -c -o hello-tcc.o hello.c
	alm-tcc -nostdlib -Wl,-Ttext=0x80800000 -Wl,-Tdata=0x80001000 -o hello-tcc.elf $(BARE)/start.o hello-tcc.o $(BARE)/console.o -ltcc1
	asc_elf2fw hello-tcc.elf hello-tcc.bin

# clang: `firmware.ld` has the addresses, and clang adds its library itself.
# `-g` puts into hello-clang.elf what a debugger reads; the image is the same.
hello-clang.bin: hello.c
	alm-clang -O2 -g -c -o hello-clang.o hello.c
	alm-clang -T $(BARE)/firmware.ld -o hello-clang.elf $(BARE)/start.o hello-clang.o $(BARE)/console.o
	asc_elf2fw hello-clang.elf hello-clang.bin

# GCC: the same script, and its library is `gcc`
hello-gcc.bin: hello.c
	alm-elf-gcc -O2 -ffreestanding -c -o hello-gcc.o hello.c
	alm-elf-gcc -nostdlib -T $(BARE)/firmware.ld -o hello-gcc.elf $(BARE)/start.o hello-gcc.o $(BARE)/console.o -lgcc
	asc_elf2fw hello-gcc.elf hello-gcc.bin

# `asc_reftrace` is the emulator without a screen: it writes the console to
# the file of `-o`. hello.s never ends, so `-u` ends its run at a text.
.PHONY: run
run: all
	asc_reftrace -q -u "Almurut II!" -o hello-s.txt hello-s.bin
	asc_reftrace -q -o hello-tcc.txt hello-tcc.bin
	asc_reftrace -q -o hello-clang.txt hello-clang.bin
	asc_reftrace -q -o hello-gcc.txt hello-gcc.bin
	cat hello-s.txt hello-tcc.txt hello-clang.txt hello-gcc.txt

.PHONY: clean
clean:
	rm -f hello-s.bin hello-s.txt
	rm -f hello-tcc.o hello-tcc.elf hello-tcc.bin hello-tcc.txt
	rm -f hello-clang.o hello-clang.elf hello-clang.bin hello-clang.txt
	rm -f hello-gcc.o hello-gcc.elf hello-gcc.bin hello-gcc.txt
