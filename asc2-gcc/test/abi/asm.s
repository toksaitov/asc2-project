# The part of the ABI test written for asa. The arguments lie on the
# stack, the first at 0(sp) on entry; the result goes in r0.
# Under the GNU General Public License v3 or later, as GCC is; see
# COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

.global a_sub
.global a_calls_g
.global a_ra
.global a_and
.global a_skewed
.global a_params_g
.global a_params_c

.section .text

# int a_sub(int a, int b): a - b
a_sub:
    lr 0(sp) r0
    lr 0x4(sp) r1
    sub r1 r0
    ret

# int a_calls_g(void): g_vsum(2, 30, 12), with the last argument pushed
# first
a_calls_g:
    push lr
    li 0xc r0
    push r0
    li 0x1e r0
    push r0
    li 0x2 r0
    push r0
    call g_vsum
    add 0xc sp
    pop lr
    ret

# int a_ra(void): 1 if g_ra gives the address after the call
a_ra:
    push lr
    call g_ra
_a_ra_back:
    li _a_ra_back r1
    cmp r1 r0
    jne _a_ra_no
    li 0x1 r0
    pop lr
    ret
_a_ra_no:
    li 0x0 r0
    pop lr
    ret

# int a_and(void *p, int mask): the bits of p that mask keeps
a_and:
    lr 0(sp) r0
    lr 0x4(sp) r1
    and r1 r0
    ret

# int a_skewed(int (*f)(void)): calls f with sp at 4 modulo 8, then at 0,
# and returns the sum of the two results. r4 keeps the caller's sp, and r5
# keeps f.
a_skewed:
    push lr
    push r4
    push r5
    lr 0xc(sp) r5
    mov sp r4
    and 0xfffffff8 sp
    sub 0x4 sp
    call r5
    push r0
    call r5
    pop r1
    add r1 r0
    mov r4 sp
    pop r5
    pop r4
    pop lr
    ret

# int a_params_g(void), int a_params_c(void): g_aligned_params(w, v) and
# c_aligned_params(w, v), with w = {PARAM_X, PARAM_Y} and v = PARAM_V of
# abi.h, the last word pushed first. sp keeps its place modulo 8, so that
# under a_skewed w and v lie at 4 and at 0 modulo 8.
a_params_g:
    li g_aligned_params r1
    jmp _a_params
a_params_c:
    li c_aligned_params r1
_a_params:
    push lr
    li 0x2008 r0
    push r0
    li 0x4006 r0
    push r0
    li 0x0 r0
    push r0
    li 0x55 r0
    push r0
    li 0x1002 r0
    push r0
    li 0x3004 r0
    push r0
    call r1
    add 0x18 sp
    pop lr
    ret
