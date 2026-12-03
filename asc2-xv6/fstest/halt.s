# void halt(void)
#
# Stops the machine after a panic of `idetest.c`. The runner of the test
# reads `r0` when the CPU stops: 0x600d is a pass, and this 1 is a failure.

.global halt

.section .text
halt:
    li 0x1 r0
    hlt
