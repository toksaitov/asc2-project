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

.PHONY: all
all: hello-s.bin hello-tcc.bin hello-clang.bin hello-gcc.bin

hello-s.bin: hello.s
	asa $< $@

hello-tcc.elf: hello.c
	alm-tcc -o $@ $<

hello-clang.elf: hello.c
	alm-clang -O2 -g -o $@ $<

hello-gcc.o: hello.c
	alm-elf-gcc -O2 -ffreestanding -c -o $@ $<

hello-gcc.elf: hello-gcc.o
	alm-elf-gcc -o $@ $<

%.bin: %.elf
	asc_elf2fw $< $@

.SECONDARY: hello-tcc.elf hello-clang.elf hello-gcc.elf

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
