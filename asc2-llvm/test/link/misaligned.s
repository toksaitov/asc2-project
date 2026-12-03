# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The probe of a `call` to an address 2 bytes into a function about 200 KB
# away. The call goes through a thunk, which is at a multiple of 4 bytes, so
# the linker checks the address that the thunk loads and reports it.

.global _start

.section .text
_start:
    call _far + 2
    hlt

    .space 204800

_far:
    ret
