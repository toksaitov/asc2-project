# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# A `call` and a `jmp` to `w`, a weak function that no file defines. Its
# address is 0, which neither reaches from the boot ROM. The linker makes
# each go to the next instruction, so the program runs on to the end and
# passes. `asa` has no `.weak`; clang assembles this file.

.global _start
.weak w

.section .text
_start:
    li 0x80030000 sp
    li 0x0 r0
    # the address of `w` is 0; `li` of a label also writes the upper half
    li w r1
    cmp 0x0 r1
    jne _park
    call w
    jmp w
    li 0x600d r0
_park:
    hlt
