# kbd-pause.s: the image of the check `kbd-pause` of machine.sh. It listens
# for keyboard interrupts on line 1, checks that no byte overran, prints
# each scancode byte in lowercase hex to the console, and parks with 0x600d
# once it sees the sentinel byte 0x1c.
#
# SPDX-License-Identifier: GPL-2.0-or-later

.section .text
main:
    li 0x80000000 r0
    li on_kbd r1
    sr r1 36(r0)
    li 0x20 r1
    li 0x0 r2
    outb r2 r1
    li 0x21 r1
    li 0xfd r2
    outb r2 r1

    li 0x80ff0000 r3
    li 0x0 r6
    sti
_loop:
    hlt
    jmp _loop

_done:
    cli
    li 0x600d r0
    hlt

_fail:
    cli
    li 0x1 r0
    hlt

on_kbd:
    li 0x64 r1
    inb r1 r0
    test 0x2 r0
    jne _kbd_fail
    li 0x60 r1
    inb r1 r4

    mov r4 r0
    shr 0x4 r0
    and 0xf r0
    call print_hex
    mov r4 r0
    and 0xf r0
    call print_hex

    add 0x1 r6
    cmp 0x1c r4
    je _kbd_done

    li 0x20 r0
    sr r0 0x14(r3)
    cmp 0x10 r6
    jae _kbd_fail
    iret

_kbd_done:
    li 0x0a r0
    sr r0 0x14(r3)
    li _done r0
    mov r0 cr1
    iret

_kbd_fail:
    li _fail r0
    mov r0 cr1
    iret

print_hex:
    cmp 0xa r0
    jb _hex_digit
    add 0x57 r0
    jmp _hex_put
_hex_digit:
    add 0x30 r0
_hex_put:
    sr r0 0x14(r3)
    ret
