# The relocations that ld.lld refuses, which BFD must refuse too: a jump to
# an address that is not a multiple of 4 bytes away, and a jump farther than
# it reaches, to a label that is no function, so no thunk carries it.

.section .text
main:
    jmp odd
    jmp far
    ret

.section .data
    .byte 0x0
odd:
    .byte 0x0

.section .far, "ax"
far:
    ret
