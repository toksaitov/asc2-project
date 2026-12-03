/*===---- alm_array.h - The array of the dot products of Alm ---------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * The registers of the array of the dot products, for the first argument of
 * __builtin_alm_array_set and __builtin_alm_array_get. Each is the number of
 * the register in the encoding of `mov`: `w0`-`w2` hold the weights of the
 * three rows, `x0`-`x2` their inputs, the low byte for the first cell.
 *
 * The builtins:
 *
 *     int  __builtin_alm_dot4(int acc, int a, int b)    acc + the products of the four bytes
 *     int  __builtin_alm_ssat(int x)                    x held in -128..127
 *     int  __builtin_alm_usat(int x)                    x held in 0..127
 *     int  __builtin_alm_popcnt(unsigned x)             the number of bits set
 *     void __builtin_alm_array_set(reg, int v)          `mov` v to a register of the array
 *     int  __builtin_alm_array_get(reg)                 `mov` from a register of the array
 *     int  __builtin_alm_dotv(int acc)                  acc + the products of all cells
 *     void __builtin_alm_dotm(const int *acc, int *out) out[i] = acc[i] + the products of row i
 *     void __builtin_alm_learn(int errors)              the delta rule, an error byte per row
 *     void __builtin_alm_xsh(int byte)                  shift a byte into the inputs
 *
 * The last six need the A bit of `cr0` in user mode.
 */

#ifndef __ALM_ARRAY_H
#define __ALM_ARRAY_H

#define ALM_W0 0
#define ALM_W1 1
#define ALM_W2 2
#define ALM_X0 4
#define ALM_X1 5
#define ALM_X2 6

#endif /* __ALM_ARRAY_H */
