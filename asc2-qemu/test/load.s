# load.s: the image of the checks of the machine. The monitor reads its
# text and data back before it runs; debug.py runs it to its park, where
# r0 holds 0x600d, r4 the byte that the console's data gave, and the TLB an
# entry for the page 0x00400000.
#
# SPDX-License-Identifier: GPL-2.0-or-later

.section .data
word:
    .ascii "ABCD"
    .asciz "data"

.section .text
main:
    li 0x80020000 sp
    li word r1
    # A write of cr7 loads the PTE for the page of cr2: frame 0x5000, P and W.
    li 0x00400000 r2
    mov r2 cr2
    li 0x00005003 r2
    mov r2 cr7
    # The console's data, at 0x14 of the bridge: a byte of the input, or
    # 0x100 when none waits.
    li 0x80ff0000 r3
    lr 0x14(r3) r4
    li 0x600d r0
    hlt
