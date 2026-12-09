# The first programs for Rach2, the small system of the machine: hello.s in
# assembly and hello.c in C, built by TinyCC, on a copy of the system's disk.
#
#     make          builds the two programs and the disk `disk.img`
#     make run      boots Rach2, types the lines of `session.in` at its
#                   shell and prints the console and the file that `hello`
#                   has written
#     make clean    removes what make has built
#
# `asc -d disk.img ../../images/rach2/rach2.bin` boots the same disk on the
# screen of the machine, in the terminal: type `hello`, and leave with
# ctrl+c.

# The SDK's files for Rach2: the first instructions of a program, `crt0.o`,
# the system calls, `syscalls.o`, a few functions for text, `text.o`, and
# their header `user.h`; and the kernel with its disk
RACH2=../../alm/rach2
IMAGES=../../images/rach2

.PHONY: all
all: disk.img

hello: hello.c
	alm-tcc -I $(RACH2) -c -o hello.o hello.c
	alm-tcc -nostdlib -o hello $(RACH2)/crt0.o hello.o $(RACH2)/text.o $(RACH2)/syscalls.o -ltcc1

hello-s: hello.s
	asa -c hello.s hello-s.o
	alm-tcc -nostdlib -o hello-s hello-s.o

# `asc_krffs` knows the file system of Rach2: it puts the programs on a copy
# of the system's disk
disk.img: hello hello-s
	cp $(IMAGES)/system.img disk.img
	asc_krffs add disk.img hello hello-s

# The run ends when the shell does, at `exit`; `-s` keeps the disk as the
# run has left it
.PHONY: run
run: disk.img
	asc_reftrace -q -n 100000000 -d disk.img -s after.img -i session.in -o session.txt $(IMAGES)/rach2.bin
	asc_krffs get after.img hello.txt hello.txt
	cat session.txt hello.txt

.PHONY: clean
clean:
	rm -f hello.o hello hello-s.o hello-s disk.img after.img session.txt hello.txt
