/* What GCC writes for the assembler: the sections, alignment, local
   labels, symbols named like registers, inline assembly and the address
   of a global.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

int sp = 1;
int counter;
const int table[4] = { 1, 2, 3, 4 };
long long wide = 5;

/* A name of each other family of registers: a control register and the
   two of the dot-product unit */
int cr8;
int w2;
int x0;

int *address(void)
{
    return &counter;
}

int stack(void)
{
    return sp;
}

int families(void)
{
    return cr8 + w2 + x0;
}

int sum(int n)
{
    int s = 0;

    while (n != 0) {
        s = s + n;
        n = n - 1;
    }
    return s;
}

void pause(void)
{
    __asm__ volatile ("nop");
}

/* An asm statement that changes the flags, as its clobber "cc" says */
int flags_asm(int a)
{
    __asm__ volatile ("cmp 0x0 %0" : : "r" (a) : "cc");
    return a;
}
