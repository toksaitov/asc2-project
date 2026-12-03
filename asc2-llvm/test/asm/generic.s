# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The parts of LLVM's syntax that the kernel's `.S` files use beside the
# syntax of `asa`: comments of C and C++, which the C preprocessor leaves
# alone where `#` starts a directive, numbers in parentheses as the
# preprocessor leaves them, a macro, a weak symbol, a section with flags,
# `.pushsection` and `.popsection`, `.balign`, and LLVM's local labels.

/* A macro that pushes its argument. */
.macro push_value value
    push \value
.endm

.section .text.boot, "ax" // the code that runs first
.global boot
.weak spare

boot:
    push_value 0x1234
    li (0x10 | 0x01) r2 // a number as the C preprocessor leaves it
    lr (4 + 4)(sp) r0
    sr r0 (fp)
1:
    jmp 2f /* forward to the next 2 */
    jmp 1b
2:
    call spare
    ret

/* A weak function: the linker may take another in its place, so the call
   above keeps its relocation. */
spare:
    ret

.pushsection .rodata, "a"
.balign 16
table:
    .long boot, spare
.popsection

    nop
