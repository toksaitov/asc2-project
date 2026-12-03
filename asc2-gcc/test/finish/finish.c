/* The program of run.sh: two functions that return complex numbers, whose
   results `finish' of GDB and of LLDB must find where the compiler puts
   them. Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

   GCC and clang each build it with -g at -O0 and at -O2, with the start
   file of the C suite, which parks the CPU with 0x600d in r0 when `main'
   returns 0.  */

/* A function that the optimizer must keep, so that the debuggers have a
   frame to stop in at -O2 too */
#define KEEP __attribute__((noinline))

/* The arguments, which the optimizer cannot know */
volatile float re = 1.5f;
volatile float im = -2.5f;
volatile double dre = 3.25;
volatile double dim = -4.75;

/* The parts of z swapped */
KEEP _Complex float flip(_Complex float z)
{
    return __builtin_complex(__imag__ z, __real__ z);
}

KEEP _Complex double dflip(_Complex double z)
{
    return __builtin_complex(__imag__ z, __real__ z);
}

int main(void)
{
    _Complex float f = flip(__builtin_complex(re, im));
    _Complex double d = dflip(__builtin_complex(dre, dim));

    return __real__ f == -2.5f && __imag__ f == 1.5f &&
           __real__ d == -4.75 && __imag__ d == 3.25 ? 0 : 1;
}
