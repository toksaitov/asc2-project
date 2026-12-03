/* CHECK calls each function of complex_callee.h under the prefix that PEER
   gives, and returns 0, or the number of the first call that has failed.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

int CHECK(void)
{
    _Complex float f;
    _Complex double d;

    f = PEER(cflip)(1, __builtin_complex(1.5f, -2.5f), 2);
    if (__real__ f != -2.5f || __imag__ f != 1.5f)
        return 1;
    d = PEER(dflip)(1, __builtin_complex(3.25, -4.75), 2);
    if (__real__ d != -4.75 || __imag__ d != 3.25)
        return 2;
    return 0;
}
