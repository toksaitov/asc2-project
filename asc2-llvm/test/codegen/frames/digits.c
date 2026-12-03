/*
 * Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 * The digits of a number, as varargs.c of asc2-tests prints them. At -O2
 * the vectorizers of LLVM made vectors of the seven divisions, which Alm
 * does not have, and the code generator stopped on them. test/frames.sh
 * checks that the optimized IR has no vectors and that clang -c compiles it.
 */

void digits(unsigned x, char *buf)
{
    buf[0] = '0' + x / 1000000 % 10;
    buf[1] = '0' + x / 100000 % 10;
    buf[2] = '0' + x / 10000 % 10;
    buf[3] = '0' + x / 1000 % 10;
    buf[4] = '0' + x / 100 % 10;
    buf[5] = '0' + x / 10 % 10;
    buf[6] = '0' + x % 10;
}
