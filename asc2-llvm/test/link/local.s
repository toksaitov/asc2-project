# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The probe of a `call` to a function of the same section that lies about
# 200 KB away, as in the long text of one big C file. Assembled by clang,
# which cannot put the distance into the `call` and leaves it to a
# relocation; the linker carries the call through a thunk that it places
# before this part, after `entry.s`. The probe passes when the value comes
# back.

.global local

.section .text
local:
    push lr
    call _far
    pop lr
    ret

    .space 204800

_far:
    li 0x1234 r0
    ret
