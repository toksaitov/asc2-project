# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The probe of `near.s` with a conditional jump to `far` of `far.s`, about
# 200 KB away, in the place of its call. The linker adds no thunk for a
# conditional jump and reports it. It is assembled by clang, as `near.s`
# is, so that the tail call of `far.s` to `tail` takes a thunk.

.global _start
.global near
.global tail
.type tail, @function

.section .text
_start:
    cmp 0x0 r0
    jne far
near:
tail:
    hlt
