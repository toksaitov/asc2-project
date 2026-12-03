# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The probe of a `jmp` to a global label of another section about 200 KB
# away that is not a function: a label inside a function, where `r3` holds a
# value. The linker takes as a tail call only a jump to a symbol of type
# function, so it reports this jump as it reports one to a local label.

.global _start
.global _back

.section .text
_start:
    li 0x1234 r3
    jmp _back

.section .text.back, "ax"
    .space 204800

_back:
    hlt
