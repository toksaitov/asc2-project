# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
#
# The first instructions of a program of the torture runner on Alm.
#
# hunt.ld of asc2-llvm puts this file alone in the boot ROM, where the CPU
# starts, and the rest of the program in RAM, of which the emulator has
# 8 MB. The stack starts at the top of RAM, below the boot ROM. The
# variables that have no starting value lie from `_edata` to `_end`, which
# hunt.ld aligns to a word, and are set to zero here a word at a time.
#
# `main` gets one argument, the name of the program, and its result goes
# to `exit` of lib.c, as C says; `exit` does not return.

.global _start
.global park
.global halt

.section .data
_name:
    .asciz "torture"
    .p2align 2
_argv:
    .long _name
    .long 0x0

.section .text
_start:
    li 0x80800000 sp

    li _edata r0
    li _end r1
    li 0x0 r2
_zero_next:
    cmp r1 r0
    jae _zero_end
    sr r2 0(r0)
    add 0x4 r0
    jmp _zero_next
_zero_end:

    li _argv r0
    push r0
    li 0x1 r0
    push r0
    call main
    push r0
    call exit

# void park(unsigned int code)
#
# Parks the CPU with the code in r0, where asc_reftrace reads it at the end
# of the run: 0x600d is a pass, and anything else a failure. libc.c of the
# hunt calls it `halt` from its own `exit` and `abort`, which lib.c takes
# the place of.
park:
halt:
    lr 0(sp) r0
    hlt
