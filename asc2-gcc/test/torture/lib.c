/*
 * Under the GNU General Public License v3 or later, as GCC is; see
 * COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later
 *
 * `abort` and `exit` of the torture runner. Each ends the run with a code
 * in r0, which asc_reftrace reads: the pass value 0x600d for `exit(0)`,
 * and so for a return of 0 from `main`, 0xdead for `abort`, and 0x10000
 * with the low 16 bits of the status for any other status of `exit`. They
 * come before the C library of the hunt in the link and so take the place
 * of its own two.
 */

#define PASS 0x600d
#define ABORT 0xdead
#define EXIT 0x10000

// The end of the run; start.s
void park(unsigned int code) __attribute__((noreturn));

void abort(void)
{
    park(ABORT);
}

void exit(int status)
{
    park(status == 0 ? PASS : EXIT | (status & 0xffff));
}
