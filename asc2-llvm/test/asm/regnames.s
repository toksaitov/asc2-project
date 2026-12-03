# Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# regnames.c in assembly, written by hand in the form that `clang -S` gives
# it: the four globals named like registers are in quotes wherever they
# appear, as labels, in `.global`, as the value of `li` and in data. The
# function "r7" is named like a register too.

.section .data
.global "fp"
.global "sp"
.global "lr"
.global "r0"
"fp":
    .long 0x10
"sp":
    .long 0x200
"lr":
    .long 0x3000
"r0":
    .long 0x40000

# The addresses of the four, which the linker writes.
addresses:
    .long "fp", "sp", "lr", "r0"

name_fp:
    .asciz "fp"
name_sp:
    .asciz "sp"
name_lr:
    .asciz "lr"
name_r0:
    .asciz "r0"

.section .text
.align 4
.global main
main:
    push lr

    # fp += sp
    li "sp" r2
    lr 0(r2) r0
    li "fp" r3
    lr 0(r3) r1
    add r0 r1
    sr r1 0(r3)

    # sp += lr
    li "lr" r2
    lr 0(r2) r0
    li "sp" r3
    lr 0(r3) r1
    add r0 r1
    sr r1 0(r3)

    # lr += r0
    li "r0" r2
    lr 0(r2) r0
    li "lr" r3
    lr 0(r3) r1
    add r0 r1
    sr r1 0(r3)

    # r0 += fp
    li "fp" r2
    lr 0(r2) r0
    li "r0" r3
    lr 0(r3) r1
    add r0 r1
    sr r1 0(r3)

    # show("fp", fp), and the same for the others
    li "fp" r0
    lr 0(r0) r0
    push r0
    li name_fp r0
    push r0
    call show
    add 0x8 sp

    li "sp" r0
    lr 0(r0) r0
    push r0
    li name_sp r0
    push r0
    call show
    add 0x8 sp

    li "lr" r0
    lr 0(r0) r0
    push r0
    li name_lr r0
    push r0
    call show
    add 0x8 sp

    li "r0" r0
    lr 0(r0) r0
    push r0
    li name_r0 r0
    push r0
    call show
    add 0x8 sp

    call "r7"
    pop lr
    ret

# Returns 0.
"r7":
    li 0x0 r0
    ret
