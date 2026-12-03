/* A 64-bit constant that the register allocator reloads keeps its value
   up to the add that reads it.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

   Alm has no move of 64 bits, so GCC moves such a value word by word,
   after a clobber of the destination (emit_move_multi_word in expr.cc).
   At the add of -9 the values of the loop fill the registers, and IRA
   left the constant and the other operand in memory.  LRA loaded
   them into registers for the add, the constant with such a move; it
   then gave the constant's own pseudo the registers of that load, removed
   the moves of the words as useless and kept the clobber, after which
   the load of -9 was dead and was removed.  At -O2 the add took whatever
   the two registers held, and csmith's seed 1004 failed so.  lra_emit_move
   in lra.cc now marks such a clobber temporary, as match_reload does its
   own, and LRA removes it at its end.  */

#include <stdlib.h>

volatile unsigned long long v = 1;
volatile unsigned int u[6] = { 9, 10, 11, 12, 13, 14 };
unsigned long long w[2];
unsigned int z[6];

__attribute__((noipa)) void f(int n)
{
    unsigned int b0 = u[0];
    unsigned int b1 = u[1];
    unsigned int b2 = u[2];
    unsigned int b3 = u[3];
    unsigned int b4 = u[4];
    unsigned int b5 = u[5];
    unsigned long long a = v;

    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) {
            b0 = b0 | b1;
            b1 = b1 + b2;
            b2 = b2 | b3;
            b3 = b3 - b4;
            b4 = b4 ^ b5;
            b5 = b5 + b0;
            a = a ^ b3;
        }
    }
    w[0] = (a - 9) ^ b4;
    z[0] = b0;
    z[1] = b1;
    z[2] = b2;
    z[3] = b3;
    z[4] = b4;
    z[5] = b5;
    w[1] = a;
}

int main(void)
{
    f(3);
    if ((w[0] ^ z[4]) != w[1] - 9)
        abort();
    exit(0);
}
