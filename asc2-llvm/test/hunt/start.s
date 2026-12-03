# The first instructions of a program of the hunt on Alm.
#
# hunt.ld puts this file alone in the boot ROM, where the CPU starts, and
# the rest of the program in RAM, which the emulator of the hunt has 8 MB
# of. The stack starts at the top of RAM, below the boot ROM. The variables
# that have no starting value lie from `_edata` to `_end`, which hunt.ld
# aligns to a word, and are set to zero here a word at a time.
#
# `main` of harness.c does not return: `exit` prints the status and calls
# `halt`.

.global _start

.section .text
_start:
    li 0x80800000 sp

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

    call main
    hlt
