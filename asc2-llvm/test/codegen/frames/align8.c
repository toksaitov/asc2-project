/*
 * Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 * A local of 8-byte alignment, and the address of its second word. The stack
 * of Alm is aligned to 4 bytes, so the local is at a multiple of 8 only when
 * the caller's sp is. The selector once took it for a multiple of 8 always
 * and wrote the address as `or 4` in place of `add 4`, which is the first
 * word half of the time; the kernel's exec read a wrong pointer so.
 * test/frames.sh runs it from `align8-run.s` with sp at both.
 */

struct pair {
    int a;
    int b;
    long long c;
};

void set(int *p);

int align8(int x)
{
    struct pair v;

    v.a = x;
    v.b = 0;
    v.c = 0;
    set(&v.b);
    return v.a + v.b;
}
