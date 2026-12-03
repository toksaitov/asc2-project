# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The start of the probe of `local.s`: it calls `local`, which returns
# 0x1234 from a function of its own section 200 KB away.

.global _start

.section .text
_start:
    li 0x80030000 sp
    call local
    cmp 0x1234 r0
    jne _fail
    li 0x600d r0
_fail:
    hlt
