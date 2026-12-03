/* A planted failure of the torture runner: the program calls `abort` from
   its second check, and the runner must name the line of that check.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include <stdlib.h>

/* volatile, so that the compiler keeps both checks */
volatile int one = 1;

int main(void)
{
    if (one != 1)
        abort();
    if (one != 2)
        abort();
    return 0;
}
