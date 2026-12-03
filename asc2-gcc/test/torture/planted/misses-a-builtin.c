/* A planted failure of the torture runner: the link misses a builtin of
   GCC, as clang leaves a call of one it does not know, and a function.
   clang's runs skip a link that misses builtins alone; this one must fail.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

/* The builtin is named for the assembler, so that neither compiler takes
   the call for one of its own. */
void planted_builtin(void) __asm__("__builtin_planted");
void link_error(void);

int main(void)
{
    planted_builtin();
    link_error();
    return 0;
}
