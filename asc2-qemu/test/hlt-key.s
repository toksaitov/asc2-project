# hlt-key.s: the image of the check `hlt-key` of machine.sh. The timer is
# masked and only the keyboard's line is open; a recorded key is due on the
# retiring `hlt` after a `nop` in the same block. In normal mode as in
# lockstep, the CPU must wake on that key, read its scancode and park with
# 0x600d in `r0`.
#
# `r7` holds the number of the current check. On a failure the program
# parks the CPU with that number in `r0`; at the end it parks with 0x600d
# in `r0`.
#
# SPDX-License-Identifier: GPL-2.0-or-later

.section .text
main:
    # The handler of line 1 of the interrupt controller, vector 9, and
    # line 1 alone opened (the timer stays masked).
    li 0x80000000 r0
    li on_kbd r1
    sr r1 36(r0)
    li 0x20 r1
    li 0x0 r2
    outb r2 r1
    li 0x21 r1
    li 0xfd r2
    outb r2 r1

    li 0x0 r6
    li 0x0 r4
    sti
    nop
    hlt
_after_hlt:
    cli

    # One keyboard interrupt, which returned to the instruction after `hlt`.
    li 0x1 r7
    cmp 0x1 r6
    jne fail
    li _after_hlt r0
    cmp r0 r2
    jne fail

    # The handler read the recorded scancode 0x1c.
    li 0x2 r7
    cmp 0x1c r4
    jne fail

    li 0x600d r0
    hlt

fail:
    mov r7 r0
    hlt

on_kbd:
    li 0x60 r1
    inb r1 r4
    add 0x1 r6
    mov cr1 r2
    iret
