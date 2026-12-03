# SPDX-License-Identifier: GPL-2.0-or-later
#
# Short trace check program for QEMU against `asc_reftrace`: exercises a
# fault (invalid instruction, vector 0), a software interrupt (`int`,
# vector 6), a timer interrupt waking `hlt` (PIT line 0, vector 8), a
# keyboard event (KBDC line 1, vector 9, delivered by `smoke.events`), and
# a final `hlt` that parks the CPU with 0x600d in `r0`.
#
# `r7` holds the number of the current check. On a failure the program
# parks the CPU with that number in `r0`; at the end it parks with 0x600d.

.section .text
main:
    li 0x80020000 sp

    # Install the four handlers in the vector table at physical 0.
    li 0x80000000 r0
    li on_invalid r1
    sr r1 0(r0)
    li on_int r1
    sr r1 24(r0)
    li on_timer r1
    sr r1 32(r0)
    li on_kbd r1
    sr r1 36(r0)

    li 0x0 r6

    # Check 1: an invalid instruction raises vector 0 without retiring.
    li 0x1 r7
    li 0x0 r3
    li 0x0 r5
_fault_insn:
    .long 0x000000ff
    cmp 0x0 r3
    jne fail
    li _fault_insn r0
    cmp r0 r5
    jne fail
    cmp 0x1 r6
    jne fail

    # Check 2: `int 0x42` retires into vector 6 with 0x42 in the cause.
    li 0x2 r7
    li 0x0 r3
    int 0x42
    cmp 0x4206 r3
    jne fail
    cmp 0x3 r6
    jne fail

    # Check 3: PIT line 0 wakes a halted CPU and returns after `hlt`.
    li 0x3 r7
    li 0x0 r3
    li 0x0 r5
    li 0xfe r0
    call set_irq_mask
    li 0x14 r0
    call set_timer
    sti
    hlt
_after_hlt:
    cli
    li 0xffff r0
    call set_timer
    cmp 0x8 r3
    jne fail
    li _after_hlt r0
    cmp r0 r5
    jne fail
    cmp 0x7 r6
    jne fail

    # Check 4: a keyboard event arrives at its retirement order on line 1.
    li 0x4 r7
    li 0x0 r2
    li 0x0 r3
    li 0x0 r4
    li 0xfd r0
    call set_irq_mask
    sti
    li 0x1000 r0
_wait_kbd:
    test 0x8 r6
    jne _got_kbd
    sub 0x1 r0
    jne _wait_kbd
    jmp fail
_got_kbd:
    cli
    cmp 0x1 r2
    jne fail
    cmp 0x1c r4
    jne fail
    cmp 0x0 r3
    jne fail
    cmp 0xf r6
    jne fail

    # Final park with the pass code.
    li 0x600d r0
    hlt

fail:
    cli
    mov r7 r0
    hlt

# Sets the PIC mask to the low byte of `r0`.
set_irq_mask:
    li 0x20 r1
    li 0x0 r2
    outb r2 r1
    li 0x21 r1
    outb r0 r1
    ret

# Starts the PIT with the period in the low 16 bits of `r0`.
set_timer:
    li 0x43 r1
    li 0x0 r2
    outb r2 r1
    li 0x40 r1
    mov r0 r2
    shr 0x8 r2
    outb r2 r1
    li 0x43 r1
    li 0x1 r2
    outb r2 r1
    li 0x40 r1
    outb r0 r1
    ret

on_invalid:
    mov cr1 r5
    mov cr5 r3
    mov r5 r0
    add 0x4 r0
    mov r0 cr1
    or 0x1 r6
    iret

on_int:
    mov cr5 r3
    or 0x2 r6
    iret

on_timer:
    mov cr5 r3
    mov cr1 r5
    or 0x4 r6
    iret

on_kbd:
    push r0
    li 0x64 r0
    inb r0 r2
    li 0x60 r0
    inb r0 r4
    li 0x64 r0
    inb r0 r3
    or 0x8 r6
    pop r0
    iret
