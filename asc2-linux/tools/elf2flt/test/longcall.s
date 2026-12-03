# longcall.s: a call that does not reach its function, so that ld.lld puts
# a thunk between them, whose `li` and `lih` hold the function's address.
# The function is in a section of its own, so that the assembler leaves the
# call to the linker.

    .section .text
    .globl _start
_start:
    call far
    hlt
    .space 0x30000

    .section .text.far
far:
    ret
