/* A planted failure of the torture runner: the program calls `abort` on
   the second return from `__builtin_setjmp`, which `__builtin_longjmp`
   makes, and the runner must name the check and the longjmp, from its
   line to that of the setjmp.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include <stdlib.h>

void *buf[5];

/* volatile, so that the compiler keeps both checks */
volatile int value;

__attribute__((noinline)) void jump(void)
{
    __builtin_longjmp(buf, 1);
}

int main(void)
{
    value = __builtin_setjmp(buf);
    if (value == 0)
        jump();
    if (value == 1)
        abort();
    return 0;
}
