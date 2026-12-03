/* The caller of the smoke test: 0 when the call returns 5.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

int f(int a, int b);

int main(void)
{
    return f(2, 3) != 5;
}
