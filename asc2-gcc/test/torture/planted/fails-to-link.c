/* A planted failure of the torture runner: the link misses two functions,
   link_error and link_error.1, whose names are the same up to the dot.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

/* No name of C has a dot, so the second is named for the assembler. */
void link_error(void);
void link_error_1(void) __asm__("link_error.1");

int main(void)
{
    link_error();
    link_error_1();
    return 0;
}
