# The first instructions of the kernel.
#
# The chip starts here after a reset, at the first word of the boot ROM, in
# kernel mode with paging and interrupts off; the linker gets this file
# first. The bridge has already copied the variables that have a starting
# value into RAM. C code needs two more things: a stack, and zeros in the
# other variables, which the linker has gathered between `_edata` and `_end`.
#
# The first page of RAM starts with the interrupt vector table, which takes
# 0x400 bytes. The rest of the page is the stack of `main` and then of the
# scheduler. Every process brings a kernel stack of its own.

.global _start

.section .text
_start:
    li 0x80001000 sp

    # No frame is above `main`: a zero ends the walk of `getcallerpcs`
    li 0x0 fp

    # From the reset on, every instruction fetch carries its address on the
    # bus (CR0_F, 0x4). With the bit clear the chip asks the bridge for "the
    # next word" while it runs through consecutive instructions, which is
    # faster.
    mov cr0 r0
    and -0x5 r0
    mov r0 cr0

    # The linker starts these variables at a multiple of 4, so they are
    # cleared a word at a time
    li _edata r0
    li _end r1
    li 0x0 r2
_zero_next:
    cmp r1 r0
    jae _zero_end
    sr r2 0(r0)
    add 0x4 r0
    jmp _zero_next
_zero_end:

    # `main` does not return
    call main
_spin:
    jmp _spin
