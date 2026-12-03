/* The half of the joint test that alm-elf-gcc compiles: main, a function
   with a frame of more than 64 KB, and the helpers of the runtime called
   from GCC's code. main returns 0 when every check passes, or the number
   of the first check that failed.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include "joint.h"
#include "helpers.h"

#define WORDS 16384

int g_id(int a)
{
    return a;
}

int g_helpers(void)
{
    if (c_id(6) != 6)
        return 40;
    return helpers();
}

/* Ten values live across the calls, more than the registers that a call
   keeps, so some of them live in the frame, beyond the 64 KB of v and out
   of the reach of a 16-bit offset. Each compare after the last call loads
   its operands from those slots through an address computed with add,
   which sets the flags; the compare must come after the loads. */
static int __attribute__((noinline)) far_compare(int a)
{
    int v[WORDS];
    int x0 = c_id(a);
    int x1 = c_id(a + 1);
    int x2 = c_id(a + 2);
    int x3 = c_id(a + 3);
    int x4 = c_id(a + 4);
    int x5 = c_id(a + 5);
    int x6 = c_id(a + 6);
    int x7 = c_id(a + 7);
    int x8 = c_id(a + 8);
    int x9 = c_id(a + 9);
    int failed = 0;

    v[0] = x0;
    v[WORDS - 1] = x9;
    c_touch(v);
    if (v[1] != x1 || v[WORDS - 2] != x8)
        failed |= 1;
    if (!(x0 < x1))
        failed |= 2;
    if (!(x2 < x3))
        failed |= 4;
    if (!(x4 < x5))
        failed |= 8;
    if (!(x6 < x7))
        failed |= 16;
    if (!(x8 < x9))
        failed |= 32;
    if (x9 <= x0 || x7 <= x2)
        failed |= 64;
    return failed;
}

int main(void)
{
    int failed;

    if (far_compare(10) != 0)
        return 1;
    if ((failed = g_helpers()) != 0)
        return 100 + failed;
    if ((failed = c_helpers()) != 0)
        return 200 + failed;
    return 0;
}
