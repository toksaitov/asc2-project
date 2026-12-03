# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The harness of live40.c on the emulator (test/frames.sh). It calls
# live40(values) as a C caller does and checks the result, that r4-r7 and fp
# are kept, and that sp comes back. It parks the CPU with 0x600d in r0 when
# every check has passed, and with the number of the first check that failed
# otherwise:
#
#     1   live40(values) is 0x20f76ee8
#     2-7 r4, r5, r6, r7, fp and sp after it

.global _start
.global touch

.section .text
_start:
    li 0x80030000 sp
    li 0x4444 r4
    li 0x5555 r5
    li 0x6666 r6
    li 0x7777 r7
    li 0x0f0f fp
    li values r0
    push r0
    call live40
    add 4 sp
    mov r0 r3
    li 1 r0
    li 0x20f76ee8 r1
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
    li 0x600d r0
fail:
    hlt

# touch(big): 0x1111 into the first word of the 64 KB and 0x2222 into the
# last, 65532 bytes above it. The argument is at sp when it is called.
touch:
    lr 0(sp) r0
    li 0x1111 r1
    sr r1 0(r0)
    li 65532 r2
    add r0 r2
    li 0x2222 r1
    sr r1 0(r2)
    ret

# The 40 words that `live40` reads
.section .data
values:
    .long 0x11
    .long 0x9e48
    .long 0x3c7f
    .long 0xdab6
    .long 0x78ed
    .long 0x1724
    .long 0xb55b
    .long 0x5392
    .long 0xf1c9
    .long 0x9000
    .long 0x2e37
    .long 0xcc6e
    .long 0x6aa5
    .long 0x8dc
    .long 0xa713
    .long 0x454a
    .long 0xe381
    .long 0x81b8
    .long 0x1fef
    .long 0xbe26
    .long 0x5c5d
    .long 0xfa94
    .long 0x98cb
    .long 0x3702
    .long 0xd539
    .long 0x7370
    .long 0x11a7
    .long 0xafde
    .long 0x4e15
    .long 0xec4c
    .long 0x8a83
    .long 0x28ba
    .long 0xc6f1
    .long 0x6528
    .long 0x35f
    .long 0xa196
    .long 0x3fcd
    .long 0xde04
    .long 0x7c3b
    .long 0x1a72
