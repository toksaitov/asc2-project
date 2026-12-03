/* Runs the checks of cases.h on the host and prints the values that
   main.c expects, as the C array of expect.h.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include <stdio.h>

#include "cases.h"

int main(void)
{
    printf("static const long long expect[] = {\n");
#define X(e) printf("    %lldLL,\n", (long long)(e));
    CASES
#undef X
    printf("};\n");
    return 0;
}
