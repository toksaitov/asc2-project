/* A call by name reaches its callee across more than 256 KB of short
   functions in one object.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

   GCC put all the functions of an object in its one .text, and ld.lld
   places a thunk only at either end of an input section, so a call more
   than 128 KB from both ends reached none: memclr and memcpy-a1 to a8 of
   the torture suite and csmith's seed 46 at -O0 failed to link.  GCC now
   puts each function in a section of its own, as clang's driver does
   (alm_option_override in alm.cc), and ld.lld places a thunk between two
   of them.  The objects keep the order of the source (no_reorder, which
   clang ignores): twice, before, middle and after, so middle is 144 KB
   from twice and from either end.  At -O2 main is in .text.startup, so the
   far call is not main's.  */

#include <stdlib.h>

static volatile int sink;

/* 36864 lines of nop, 144 KB of code, more than a call reaches.  */
#define NOP1 "nop\n\t"
#define NOP4 NOP1 NOP1 NOP1 NOP1
#define NOP16 NOP4 NOP4 NOP4 NOP4
#define NOP64 NOP16 NOP16 NOP16 NOP16
#define NOP256 NOP64 NOP64 NOP64 NOP64
#define NOP1K NOP256 NOP256 NOP256 NOP256
#define NOP4K NOP1K NOP1K NOP1K NOP1K
#define FAR \
    __asm__ volatile(NOP4K NOP4K NOP4K NOP4K NOP4K NOP4K NOP4K NOP4K NOP4K)

#define KEEP __attribute__((noinline, noipa, no_reorder))

KEEP int twice(int x)
{
    return 2 * x;
}

KEEP void before(void)
{
    FAR;
    sink++;
}

KEEP int middle(int x)
{
    return twice(x) + 1;
}

KEEP void after(void)
{
    FAR;
    sink++;
}

int main(void)
{
    sink = 1;
    before();
    after();
    if (middle(sink) != 7)
        abort();
    return 0;
}
