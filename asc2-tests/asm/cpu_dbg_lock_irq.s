# The lock of the debug port (`cr8`) with an interrupt request at the write.
#
# The program opens the interrupt line of the RP2040, lets interrupts in and
# writes the key to `cr8`. The test on the chip (`../chip/Makefile`, the
# target `lock-irq`) runs it many times and raises the line in another clock
# each time, so that the request comes before the write of the key, in each
# of its clocks, and after it. The CPU takes an interrupt between two
# instructions only: the write must lock the port in its own clock in every
# run, and the pin of the port must show nothing from that clock on.
#
# The handler closes the line, counts in `r6` and returns. The emulator has
# neither the debug port nor a way to raise the line by the clock, so the
# program is no test of `tests.mk`.
#
# `r7` holds the number of the current check. On a failure the program parks
# the CPU with that number in `r0`; at the end it parks with 0x600d in `r0`.

.section .text
main:
    li 0x80020000 sp

    li 0x80000000 r0
    li on_rp r1
    sr r1 40(r0)

    li 0x0 r6

    # A reset leaves the port open.
    li 0x1 r7
    mov cr8 r0
    cmp 0x0 r0
    jne fail

    # The line of the RP2040 alone is open (a set bit of the mask closes a
    # line), and interrupts are let in.
    li 0xfb r0
    call set_irq_mask
    li 0x4c4f434b r3
    sti

    # The key locks the port, whenever the request comes.
    li 0x2 r7
    mov r3 cr8
    mov cr8 r0
    cmp 0x1 r0
    jne fail

    # The request is served at most once, for the handler closes the line.
    li 0x3 r7
    li 0x40 r4
_wait:
    sub 0x1 r4
    jne _wait
    cli
    cmp 0x1 r6
    ja fail
    mov cr8 r0
    cmp 0x1 r0
    jne fail

    li 0x600d r0
    hlt

fail:
    cli
    mov r7 r0
    hlt

# Sets the mask of the interrupt controller to the low byte of `r0`.
set_irq_mask:
    li 0x20 r1
    li 0x0 r2
    outb r2 r1
    li 0x21 r1
    outb r0 r1
    ret

on_rp:
    push r0
    push r1
    push r2
    add 0x1 r6
    li 0xff r0
    call set_irq_mask
    pop r2
    pop r1
    pop r0
    iret
