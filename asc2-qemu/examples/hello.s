# hello.s: a program of Linux for Alm with no C library. It makes two
# system calls, `int 0x80` with the number in r7 and the arguments from r0:
# write(1, msg, 6) and exit(0). ld.lld links it as a static ELF.

.section .data
_msg:
    .ascii "hello\n"

.section .text
.global _start
_start:
# write(1, _msg, 6)
    li 0x1 r0
    li _msg r1
    li 0x6 r2
    li 0x40 r7
    int 0x80
# exit(0)
    li 0x0 r0
    li 0x5d r7
    int 0x80
