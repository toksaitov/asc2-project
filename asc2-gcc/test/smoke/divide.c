/* A program of the smoke test that needs libgcc: the machine has no
   instruction that divides, so `seven / two` calls `__divsi3`. 0 when the
   quotient is 3.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

int seven = 7;
int two = 2;

int main(void)
{
    return seven / two != 3;
}
