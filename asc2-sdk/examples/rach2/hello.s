# hello.s: the first program in assembly for Rach2. It makes two system
# calls and uses no library. A system call is `int 0x80` with the number
# of the call in `r0` and its arguments in `r1`, `r2` and `r3`; the numbers
# are those of Linux for the i386.

.global _start

.section .data
message:
    .ascii "Hello from assembly!\n"

.section .text
_start:
    # write(1, message, 21): 1 is the console, 21 the number of bytes
    li 0x4 r0
    li 0x1 r1
    li message r2
    li 0x15 r3
    int 0x80

    # exit(0)
    li 0x1 r0
    li 0x0 r1
    int 0x80
