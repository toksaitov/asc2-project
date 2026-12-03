/* The half of the joint test that clang compiles: the functions that
   gcc.c calls across the padding, and the helpers of the runtime called
   from clang's code.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include "joint.h"
#include "helpers.h"

int c_id(int a)
{
    return a;
}

// Makes the array of the caller live, so that its frame is kept
void c_touch(int *v)
{
    v[1] = v[0] + 1;
    v[16382] = v[16383] - 1;
}

int c_helpers(void)
{
    if (g_id(5) != 5)
        return 20;
    return helpers();
}
