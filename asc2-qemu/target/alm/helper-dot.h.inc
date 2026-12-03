/*
 * The helpers of the dot-product unit.
 *
 * The translation decodes each instruction as `cpu_decode` of `asc.h`
 * does, raises the privileged exception for the six instructions on the
 * array in user mode with A of cr0 clear before it calls a helper, writes
 * a returned value to the destination register, and sets the flags of
 * `dotv`. The helpers compute, and those of the six set `dot_used`.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

/* `mov wN r`, `mov xN r`: the register of the array N, 0-2 or 4-6. */
DEF_HELPER_2(mfa, i32, env, i32)
/* `mov r wN`, `mov r xN`: writes the register of the array N. */
DEF_HELPER_3(mta, void, env, i32, i32)
/* `dotv`: the value plus the products of every cell of the array. */
DEF_HELPER_2(dotv, i32, env, i32)
/* `dotm rB`: adds the products of row i to rB + i. */
DEF_HELPER_2(dotm, void, env, i32)
/* `learn`: corrects the weights of each row by its byte of the error. */
DEF_HELPER_2(learn, void, env, i32)
/* `xsh`: moves the inputs on by one cell, the low byte first. */
DEF_HELPER_2(xsh, void, env, i32)
/* `ssat`, `usat`: the value held in -128..127 or 0..127. */
DEF_HELPER_FLAGS_1(ssat, TCG_CALL_NO_RWG_SE, i32, i32)
DEF_HELPER_FLAGS_1(usat, TCG_CALL_NO_RWG_SE, i32, i32)
/* `dot4 rA rB rC`: rC plus the products of the signed bytes of rA and rB. */
DEF_HELPER_FLAGS_3(dot4, TCG_CALL_NO_RWG_SE, i32, i32, i32, i32)
