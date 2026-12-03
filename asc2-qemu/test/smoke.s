# smoke.s: the image of the check `smoke` of machine.sh. Its text reads the
# string of its data a byte at a time, prints it on the console of the
# bridge, and parks the CPU with 0x600d in `r0`.

.section .data
message:
    .asciz "smoke: the text has read the data\n"

.section .text
main:
    li 0x80020000 sp
    li 0x80ff0000 r3
    li message r2
_next:
    lrbu 0(r2) r0
    cmp 0x0 r0
    je _end
# The console's status has 0x2 while it can take an output byte.
_wait:
    lr 0x10(r3) r1
    test 0x2 r1
    je _wait
    sr r0 0x14(r3)
    add 0x1 r2
    jmp _next
_end:
    li 0x600d r0
    hlt
