# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The harness of vla8.c on the emulator (test/frames.sh). It calls vla8(3)
# twice, the second time with sp 4 bytes lower. mark(p) writes 0x2220 and
# the low three bits of p into the word after p, and vla8 returns that word
# plus 2, which is 0x2222 only when its local of 8-byte alignment is at a
# multiple of 8. It parks the CPU with 0x600d in r0 when every check has
# passed, and with the number of the first check that failed otherwise:
#
#     1 vla8(3) is 0x2222, the caller's sp at a multiple of 8
#     2 vla8(3) is 0x2222, the caller's sp 4 bytes past one
#     3 sp comes back

.global _start
.global mark

.section .text
_start:
    li 0x80030000 sp
    li 3 r0
    push r0
    call vla8
    add 4 sp
    mov r0 r3
    li 1 r0
    cmp 0x2222 r3
    jne fail
    push r0
    li 3 r0
    push r0
    call vla8
    add 8 sp
    mov r0 r3
    li 2 r0
    cmp 0x2222 r3
    jne fail
    li 3 r0
    li 0x80030000 r1
    cmp r1 sp
    jne fail
    li 0x600d r0
fail:
    hlt

# mark(p): 0x2220 and the low three bits of p into the word at p + 4. The
# argument is at sp when it is called.
mark:
    lr 0(sp) r0
    mov r0 r1
    and 7 r1
    or 0x2220 r1
    sr r1 4(r0)
    ret
