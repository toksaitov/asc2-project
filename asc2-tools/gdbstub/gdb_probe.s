# gdb_probe.s: prints a dot, spins until the debugger writes 1 to `flag`,
# then parks with 0x600d in `r0`. The debug server's check interrupts it and
# writes the word; the dot shows the check that the machine has run.

.section .data
flag:
    .long 0x0

.section .text
main:
    li 0x80ff0000 r3
_ready:
    lr 0x10(r3) r0
    test 0x2 r0
    je _ready
    li 0x2e r0
    sr r0 0x14(r3)
    li flag r1
_wait:
    lr 0x0(r1) r0
    cmp 0x1 r0
    jne _wait
    li 0x600d r0
    hlt
