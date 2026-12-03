# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The harness of spills.mir and relax.mir on the emulator (test/frames.sh).
# It calls each function as a C caller does, the argument pushed, and checks
# the result, that r4-r7 and fp are kept, and that sp comes back. It parks
# the CPU with 0x600d in r0 when every check has passed, and with the number
# of the first check that failed otherwise:
#
#     1   frames(values) is the sum of its 43 words, 6042
#     2-7 r4, r5, r6, r7, fp and sp after it
#     8   relax(0) is 1: the long jump over 132000 bytes
#     9   relax(5) is 2: through the 132000 bytes

.global _start

.section .text
_start:
    li 0x80030000 sp
    li 0x4444 r4
    li 0x5555 r5
    li 0x6666 r6
    li 0x7777 r7
    li 0x0f0f fp
    # frames(values)
    li values r0
    push r0
    call frames
    add 4 sp
    mov r0 r3
    li 1 r0
    li 6042 r1
    cmp r1 r3
    jne fail
    li 2 r0
    cmp 0x4444 r4
    jne fail
    li 3 r0
    cmp 0x5555 r5
    jne fail
    li 4 r0
    cmp 0x6666 r6
    jne fail
    li 5 r0
    cmp 0x7777 r7
    jne fail
    li 6 r0
    cmp 0x0f0f fp
    jne fail
    li 7 r0
    li 0x80030000 r1
    cmp r1 sp
    jne fail
    # relax(0) and relax(5)
    li 0 r0
    push r0
    call relax
    add 4 sp
    mov r0 r3
    li 8 r0
    li 1 r1
    cmp r1 r3
    jne fail
    li 5 r0
    push r0
    call relax
    add 4 sp
    mov r0 r3
    li 9 r0
    li 2 r1
    cmp r1 r3
    jne fail
    li 0x600d r0
fail:
    hlt

# The 40 words that `frames` adds up: 7 * i + 1
.section .data
values:
    .long 1
    .long 8
    .long 15
    .long 22
    .long 29
    .long 36
    .long 43
    .long 50
    .long 57
    .long 64
    .long 71
    .long 78
    .long 85
    .long 92
    .long 99
    .long 106
    .long 113
    .long 120
    .long 127
    .long 134
    .long 141
    .long 148
    .long 155
    .long 162
    .long 169
    .long 176
    .long 183
    .long 190
    .long 197
    .long 204
    .long 211
    .long 218
    .long 225
    .long 232
    .long 239
    .long 246
    .long 253
    .long 260
    .long 267
    .long 274
