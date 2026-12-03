# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The probe of a `jmp` to a label of another section about 200 KB away, a
# jump inside a function, where `r3` holds a value. A thunk through `r3`
# would lose the value, so the linker reports the jump: it adds a thunk only
# for a `call` and for a tail call, a `jmp` to the start of a function.

.global _start

.section .text
_start:
    li 0x1234 r3
    jmp _back

.section .text.back, "ax"
    .space 204800

_back:
    hlt
