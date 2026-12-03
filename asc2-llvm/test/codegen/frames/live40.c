/*
 * Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

/*
 * 40 values live at once in a frame of 64 KB, compiled by clang at -O0 and
 * -O2 (test/frames.sh). The loads are volatile, so they stay in their order,
 * and the result mixes the values from the last one loaded to the first, so
 * every value waits in a register or in the frame until all 40 are loaded,
 * and across a call. `touch`, in `live40-run.s`, gets the address of the
 * 64 KB and writes its first and its last word, and the function reads them
 * back. `live40-run.s` calls the function and checks its result.
 */

void touch(volatile unsigned *big);

unsigned live40(volatile unsigned *v)
{
    volatile unsigned big[16384];
    unsigned a0 = v[0];
    unsigned a1 = v[1];
    unsigned a2 = v[2];
    unsigned a3 = v[3];
    unsigned a4 = v[4];
    unsigned a5 = v[5];
    unsigned a6 = v[6];
    unsigned a7 = v[7];
    unsigned a8 = v[8];
    unsigned a9 = v[9];
    unsigned a10 = v[10];
    unsigned a11 = v[11];
    unsigned a12 = v[12];
    unsigned a13 = v[13];
    unsigned a14 = v[14];
    unsigned a15 = v[15];
    unsigned a16 = v[16];
    unsigned a17 = v[17];
    unsigned a18 = v[18];
    unsigned a19 = v[19];
    unsigned a20 = v[20];
    unsigned a21 = v[21];
    unsigned a22 = v[22];
    unsigned a23 = v[23];
    unsigned a24 = v[24];
    unsigned a25 = v[25];
    unsigned a26 = v[26];
    unsigned a27 = v[27];
    unsigned a28 = v[28];
    unsigned a29 = v[29];
    unsigned a30 = v[30];
    unsigned a31 = v[31];
    unsigned a32 = v[32];
    unsigned a33 = v[33];
    unsigned a34 = v[34];
    unsigned a35 = v[35];
    unsigned a36 = v[36];
    unsigned a37 = v[37];
    unsigned a38 = v[38];
    unsigned a39 = v[39];
    unsigned acc;

    touch(big);
    acc = a39;
    acc = ((acc ^ a38) << 1) + (acc >> 3);
    acc = ((acc ^ a37) << 1) + (acc >> 3);
    acc = ((acc ^ a36) << 1) + (acc >> 3);
    acc = ((acc ^ a35) << 1) + (acc >> 3);
    acc = ((acc ^ a34) << 1) + (acc >> 3);
    acc = ((acc ^ a33) << 1) + (acc >> 3);
    acc = ((acc ^ a32) << 1) + (acc >> 3);
    acc = ((acc ^ a31) << 1) + (acc >> 3);
    acc = ((acc ^ a30) << 1) + (acc >> 3);
    acc = ((acc ^ a29) << 1) + (acc >> 3);
    acc = ((acc ^ a28) << 1) + (acc >> 3);
    acc = ((acc ^ a27) << 1) + (acc >> 3);
    acc = ((acc ^ a26) << 1) + (acc >> 3);
    acc = ((acc ^ a25) << 1) + (acc >> 3);
    acc = ((acc ^ a24) << 1) + (acc >> 3);
    acc = ((acc ^ a23) << 1) + (acc >> 3);
    acc = ((acc ^ a22) << 1) + (acc >> 3);
    acc = ((acc ^ a21) << 1) + (acc >> 3);
    acc = ((acc ^ a20) << 1) + (acc >> 3);
    acc = ((acc ^ a19) << 1) + (acc >> 3);
    acc = ((acc ^ a18) << 1) + (acc >> 3);
    acc = ((acc ^ a17) << 1) + (acc >> 3);
    acc = ((acc ^ a16) << 1) + (acc >> 3);
    acc = ((acc ^ a15) << 1) + (acc >> 3);
    acc = ((acc ^ a14) << 1) + (acc >> 3);
    acc = ((acc ^ a13) << 1) + (acc >> 3);
    acc = ((acc ^ a12) << 1) + (acc >> 3);
    acc = ((acc ^ a11) << 1) + (acc >> 3);
    acc = ((acc ^ a10) << 1) + (acc >> 3);
    acc = ((acc ^ a9) << 1) + (acc >> 3);
    acc = ((acc ^ a8) << 1) + (acc >> 3);
    acc = ((acc ^ a7) << 1) + (acc >> 3);
    acc = ((acc ^ a6) << 1) + (acc >> 3);
    acc = ((acc ^ a5) << 1) + (acc >> 3);
    acc = ((acc ^ a4) << 1) + (acc >> 3);
    acc = ((acc ^ a3) << 1) + (acc >> 3);
    acc = ((acc ^ a2) << 1) + (acc >> 3);
    acc = ((acc ^ a1) << 1) + (acc >> 3);
    acc = ((acc ^ a0) << 1) + (acc >> 3);
    return acc + big[0] + big[16383];
}
