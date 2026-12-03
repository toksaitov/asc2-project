# `halt` of the hunt on Alm: the end of the program.
#
# `exit` of libc.c has already printed the status, so `halt` parks the CPU
# with the pass value 0x600d in `r0`, as start.s does when `main` returns 0.
# The emulator then ends with status 0, and any other status means that the
# program has crashed or has not ended within the bound.

.global halt

.section .text
halt:
    li 0x600d r0
    hlt
