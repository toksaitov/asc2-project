/*
 * Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 * A local of 8-byte alignment in a function with an array of variable
 * length. The prologue aligns sp for the local, and the array then moves sp,
 * so the local is reached from a base register that keeps the aligned sp.
 * Without it the frame was not aligned and the local lay 4 bytes past a
 * multiple of 8 when the caller's sp did. test/frames.sh runs it from
 * `vla8-run.s` with sp at both.
 */

void mark(int *p);

int vla8(int n)
{
    _Alignas(8) int a[2];
    int v[n];
    int i;

    for (i = 0; i < n; i++)
        v[i] = i;
    a[0] = v[n - 1];
    mark(a);
    return a[0] + a[1];
}
