/* A planted failure of the torture runner: after `__builtin_longjmp` has
   come back to one `__builtin_setjmp`, the program calls `abort` on the
   first return from a second. Under the GNU General Public License v3 or
   later, as GCC is; see COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
   The runner must name the line of the first as the one the longjmp came
   to, so that the abort is not taken for one on the second return from
   the second.  */

#include <stdlib.h>

void *buf[5];

/* volatile, so that the compiler keeps the checks */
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
    value = __builtin_setjmp(buf);
    if (value == 0)
        abort();
    return 0;
}
