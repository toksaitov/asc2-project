/*
    Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
    See https://llvm.org/LICENSE.txt for license information.
    SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

    The flag -mlong-calls, which arch/alm/Makefile gives every file of the
    kernel. The driver refused it ("unsupported option '-mlong-calls' for
    target 'alm'"), so no file of the kernel compiled. With the flag, a call
    by name loads the address of the function into a register and calls
    through it; -mno-long-calls after it gives the near call back.
*/

// RUN: clang --target=alm -mlong-calls -O2 -S %s -o - | FileCheck %s
// RUN: clang --target=alm -mlong-calls -mno-long-calls -O2 -S %s -o - | FileCheck --check-prefix=NEAR %s

int printk(const char *fmt, ...);

// CHECK-LABEL: f:
// CHECK:       li printk [[R:r[0-9]]]
// CHECK-NEXT:  call [[R]]
// NEAR-LABEL:  f:
// NEAR:        call printk
int f(int a)
{
    return printk("%d", a);
}
