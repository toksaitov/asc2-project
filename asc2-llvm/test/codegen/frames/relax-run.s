# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The harness of relax-all.mir on the emulator (test/frames.sh). It parks the
# CPU with 0x600d in r0 when every check has passed, and with the number of
# the first check that failed otherwise:
#
#     1   relax_all(0) is 36: the long jump with every register live,
#         through r3 pushed and popped
#     2-7 r4, r5, r6, r7, fp and sp after it
#     8   relax_all(1) is 100: through the 132000 bytes

.global _start

.section .text
_start:
    li 0x80030000 sp
    li 0x4444 r4
    li 0x5555 r5
    li 0x6666 r6
    li 0x7777 r7
    li 0x0f0f fp
    li 0 r0
    push r0
    call relax_all
    add 4 sp
    mov r0 r3
    li 1 r0
    li 36 r1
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
    li 1 r0
    push r0
    call relax_all
    add 4 sp
    mov r0 r3
    li 8 r0
    li 100 r1
    cmp r1 r3
    jne fail
    li 0x600d r0
fail:
    hlt
