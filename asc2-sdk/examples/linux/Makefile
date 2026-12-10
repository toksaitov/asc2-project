# The first programs for Linux on Alm: hello.s in assembly, which makes its
# system calls itself, and hello.c in C, with the C library musl.
#
#     make          builds the two programs and the disk `disk.img`
#     make run      boots Linux, types the lines of `session.in` at its
#                   shell and prints the console
#     make clean    removes what make has built
#
# `asc --ram 8M -d disk.img ../../images/linux/loader.bin` boots the same disk on
# the screen of the machine, in the terminal: type `take hello`, then
# `./hello`, and leave with ctrl+c. On a Linux computer `qemu-alm hello`
# runs the program with no kernel of Alm at all.

# The SDK's files for Linux: the headers and the library of musl with the
# headers of the kernel; and the loader with the disk that it starts, which
# holds the kernel and its file system
sdk := $(shell asc2-python -I -c "import sys; from pathlib import Path; print(Path(sys.base_prefix).resolve().parents[1].as_posix())")
empty :=
space := $(empty) $(empty)
escape = $(subst $(space),\$(space),$(1))
export GUEST := $(sdk)/alm/linux
export IMAGES := $(sdk)/images/linux

.PHONY: all
all: disk.img hello-s

# The kernel loads a program at 0x00400000, and a program brings its C
# library with it (`-static`). The files crt1.o, crti.o and crtn.o are the
# first and the last instructions that musl gives a program.
hello: hello.c $(foreach file,crt1.o crti.o crtn.o libc.a,$(call escape,$(GUEST)/lib/$(file))) $(call escape,$(GUEST)/include/stdio.h)
	alm-clang -O2 -fhosted -nostdinc -isystem "$$GUEST/include" -c -o hello.o hello.c
	alm-clang -nostartfiles -Wl,-static,--image-base=0x00400000 -o hello "$$GUEST/lib/crt1.o" "$$GUEST/lib/crti.o" hello.o -L"$$GUEST/lib" -lc "$$GUEST/lib/crtn.o"

hello-s: hello.s
	asa -c hello.s hello-s.o
	alm-ld.lld -static --image-base=0x00400000 -o hello-s hello-s.o

# No tool here writes a file system of Linux, so the program goes on the
# disk behind the file system, where `take` of the system finds it: `dd`
# fills it with zeros to whole sectors of 4096 bytes, and `cat` puts it
# after a copy of the system's disk
disk.img: hello $(call escape,$(IMAGES)/disk.img)
	dd if=hello of=hello.sectors bs=4096 conv=sync
	cat "$$IMAGES/disk.img" hello.sectors > disk.img.new
	mv disk.img.new disk.img

# The machine with 8 MB of RAM. A line of `session.in` is typed at each
# prompt, and the run ends when the kernel has halted.
.PHONY: run
run: disk.img
	asc_reftrace --ram 8M -q -n 40000000000 -d disk.img -i session.in -p "# " -u "System halted" -o session.txt "$$IMAGES/loader.bin"
	cat session.txt

.PHONY: clean
clean:
	rm -f hello.o hello hello-s.o hello-s hello.sectors disk.img.new disk.img session.txt
