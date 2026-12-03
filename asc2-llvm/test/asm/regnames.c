/*
    Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
    See https://llvm.org/LICENSE.txt for license information.
    SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

    Globals of C named like registers of Alm. The compiler writes such a name
    in quotes, as `"fp"`, so that the assembler does not take it for the
    register. The program changes each of the four and prints them.
*/

#include "out.h"

int fp = 0x10;
int sp = 0x200;
int lr = 0x3000;
int r0 = 0x40000;

int main(void)
{
    fp += sp;
    sp += lr;
    lr += r0;
    r0 += fp;

    show("fp", fp);
    show("sp", sp);
    show("lr", lr);
    show("r0", r0);

    return 0;
}
