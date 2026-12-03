# until-irq.s: the image of the check `last-step` of machine.sh, run in
# lockstep with `until=ok`. The timer expires in the step of the store that
# prints the "k" of "ok", so `pic_deliver_irq` delivers vector 8 before the
# run stops. A stopped debugger must see `ip` at `on_timer` (`r4`), `cr1`
# at `_after_until` (`r5`), and `cr5` equal to 8.
#
# SPDX-License-Identifier: GPL-2.0-or-later

.section .text
main:
    # The handler of line 0 of the interrupt controller, vector 8, and
    # line 0 opened.
    li 0x80000000 r0
    li on_timer r4
    sr r4 32(r0)
    li _after_until r5
    li 0x20 r1
    li 0x0 r2
    outb r2 r1
    li 0x21 r1
    li 0xfe r2
    outb r2 r1

    # Load the bridge address and the two bytes before starting the timer,
    # so the count of instructions from the low-byte write to the store of
    # "k" is fixed.
    li 0x80ff0000 r3
    li 0x6f r6
    li 0x6b r7

    # High byte 0, low byte 5: the timer steps on the write itself (1),
    # then `sr` of "o" (2), `sti` (3), `nop` (4), and `sr` of "k" (5),
    # where it reaches 0 and requests vector 8.
    li 0x43 r1
    li 0x0 r2
    outb r2 r1
    li 0x40 r1
    outb r2 r1
    li 0x43 r1
    li 0x1 r2
    outb r2 r1
    li 0x40 r1
    li 0x5 r2
    outb r2 r1

    sr r6 0x14(r3)
    sti
    nop
    sr r7 0x14(r3)
_after_until:
    jmp _after_until

on_timer:
    iret
