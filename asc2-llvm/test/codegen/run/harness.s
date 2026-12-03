# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# The harness of run.ll on the emulator (test/codegen.sh, part 2). It calls
# `run`, which takes no argument, and parks the CPU with 0x600d in r0 when
# `run` returns 0, and with the number of the first wrong result otherwise.

.global _start

.section .text
_start:
    li 0x80030000 sp
    call run
    cmp 0 r0
    jne fail
    li 0x600d r0
fail:
    hlt
