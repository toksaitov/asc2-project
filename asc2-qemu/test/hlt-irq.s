# hlt-irq.s: the image of the check `hlt-irq` of machine.sh, run in
# lockstep. The timer requests an interrupt in the step of a `hlt`, after
# the `hlt` has retired. `asc_reftrace` delivers the request at the end of
# that step, so the first instruction of the handler runs in the next step
# and reads the counter just reloaded with the period. A turn of the
# devices between the two, a wait of the halted CPU, would leave one less.
#
# `r7` holds the number of the current check. On a failure the program
# parks the CPU with that number in `r0`; at the end it parks with 0x600d
# in `r0`.
#
# SPDX-License-Identifier: GPL-2.0-or-later

.section .text
main:
    # The handler of line 0 of the interrupt controller, the vector 8, and
    # the line opened.
    li 0x80000000 r0
    li on_timer r1
    sr r1 32(r0)
    li 0x20 r1
    li 0x0 r2
    outb r2 r1
    li 0x21 r1
    li 0xfe r2
    outb r2 r1

    # The period 0x41: the high byte, then the low byte, whose write starts
    # the counter at the period. The timer steps once in each step, that of
    # the write too, and requests in its 0x41st, 0x40 instructions after
    # the write: those of the loop, `sti`, `inb` and the `hlt`.
    li 0x0 r6
    li 0x43 r1
    li 0x0 r2
    outb r2 r1
    li 0x40 r1
    outb r2 r1
    li 0x43 r1
    li 0x1 r2
    outb r2 r1
    li 0x40 r1
    li 0x41 r2
    outb r2 r1
    li 0x1e r5
_wait:
    sub 0x1 r5
    jne _wait
    sti
    inb r1 r4
    hlt
_after_hlt:
    cli

    # In the step before the `hlt` the counter was 2, so the step of the
    # `hlt` made the request.
    li 0x1 r7
    cmp 0x2 r4
    jne fail

    # One interrupt, which returned to the instruction after the `hlt`.
    li 0x2 r7
    cmp 0x1 r6
    jne fail
    li _after_hlt r0
    cmp r0 r2
    jne fail

    # The handler found the counter at the period: no turn of the devices
    # came between the `hlt` and the handler.
    li 0x3 r7
    cmp 0x41 r3
    jne fail

    li 0x600d r0
    hlt

fail:
    mov r7 r0
    hlt

# The first instruction of the handler reads the counter.
on_timer:
    inb r1 r3
    add 0x1 r6
    mov cr1 r2
    iret
