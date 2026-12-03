/* Runs the checks of cases.h on Alm against the values that expect.c has
   computed on the host. main returns the number of the first check that
   fails, or 0. With PLANT defined to the number of a check, that check
   expects a value one off, so that the run must fail.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include "cases.h"
#include "expect.h"

#ifndef PLANT
#define PLANT 0
#endif

int main(void)
{
    int n = 0;

#define X(e)                                                            \
    n++;                                                                \
    if ((long long)(e) != expect[n - 1] + (n == PLANT))                 \
        return n;
    CASES
#undef X

    return 0;
}
