# The relocated words: an object whose instructions and data take every
# kind of relocation that a program has, linked by ld.lld and relocated by
# BFD with its sections at the same addresses. The words must agree.
#
# The jumps and calls go to other sections, so the assembler cannot resolve
# them and leaves an R_ALM_REL16 for each: `.lower` lies before `.text`, a
# backward displacement, and `.upper` after it, a forward one. `absent` is
# an undefined weak function, whose call goes to the next instruction.

.section .lower, "ax"
back:
    ret

.section .text
main:
    call back
    jmp back
    call ahead
    jne ahead
    call absent
    li value r0
    li value+0x1234 r1
    li value-0x8 r2
    li ahead+0x10 r3
    ret

.section .upper, "ax"
    nop
ahead:
    ret

.section .data
    .long 0x0
value:
    .long main
    .long value+0x4
    .long ahead-0x4

.weak absent
