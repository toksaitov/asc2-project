# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The harness of align8.c on the emulator (test/frames.sh). It calls
# align8(0x1111) twice, the second time with sp 4 bytes lower, so that the
# local of 8-byte alignment lies once at a multiple of 8 and once not.
# set(p) writes 0x2222 through p, which must be the second word of the
# local. It parks the CPU with 0x600d in r0 when every check has passed, and
# with the number of the first check that failed otherwise:
#
#     1 align8(0x1111) is 0x3333, the local 4 bytes past a multiple of 8
#     2 align8(0x1111) is 0x3333, the local at a multiple of 8
#     3 sp comes back

.global _start
.global set

.section .text
_start:
    li 0x80030000 sp
    li 0x1111 r0
    push r0
    call align8
    add 4 sp
    mov r0 r3
    li 1 r0
    cmp 0x3333 r3
    jne fail
    push r0
    li 0x1111 r0
    push r0
    call align8
    add 8 sp
    mov r0 r3
    li 2 r0
    cmp 0x3333 r3
    jne fail
    li 3 r0
    li 0x80030000 r1
    cmp r1 sp
    jne fail
    li 0x600d r0
fail:
    hlt

# set(p): 0x2222 into the word at p. The argument is at sp when it is called.
set:
    lr 0(sp) r0
    li 0x2222 r1
    sr r1 0(r0)
    ret
