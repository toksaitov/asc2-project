# hello.s: the first program in assembly for Linux on Alm. It makes two
# system calls and uses no library. A system call is `int 0x80` with the
# number of the call in `r7` and its arguments from `r0` on.

.global _start

.section .data
message:
    .ascii "Hello from assembly!\n"

.section .text
_start:
    # write(1, message, 21): 1 is the standard output, 21 the number of bytes
    li 0x1 r0
    li message r1
    li 0x15 r2
    li 0x40 r7
    int 0x80

    # exit(0)
    li 0x0 r0
    li 0x5d r7
    int 0x80
