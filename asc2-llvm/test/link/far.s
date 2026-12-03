# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The far part of the probe of the linker's thunks; see `near.s`.

.global far

.section .text
far:
    push lr
    # backward, through a thunk
    call near
    pop lr
    # a tail call, backward, through a thunk
    jmp tail
