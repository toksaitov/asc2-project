# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The near part of the probe of the linker's thunks, at the start of the
# boot ROM. `far.s` lies about 200 KB further, beyond the 128 KB that a
# `call` reaches, so the linker carries each call and jump between the two
# parts through a thunk. The probe passes when the value comes back.
#
# The linker takes a far `jmp` as a tail call only to a symbol of type
# function, which `asa` does not write, so this file is assembled by clang.

.global _start
.global near
.global tail
.type tail, @function

.section .text
_start:
    li 0x80030000 sp
    # forward, through a thunk
    call far
    cmp 0x1234 r0
    jne _fail
    li 0x600d r0
_fail:
    hlt

# Called back from `far`
near:
    li 0x1200 r0
    ret

# Jumped to from `far` as a tail call: returns to `_start` through `lr`
tail:
    add 0x34 r0
    ret
