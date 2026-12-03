/* The functions of complex numbers, which TinyCC lacks, under the prefix
   that SELF gives: gcc.c and clang.c define them.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later

   A complex argument takes the words of its two parts, the real part
   first, and a complex result goes to the place whose address the caller
   passes as a hidden first argument, as a structure does, whatever its
   size.  */

// The parts of z swapped, when the arguments around it are 1 and 2
_Complex float SELF(cflip)(int k, _Complex float z, int m)
{
    if (k != 1 || m != 2)
        return 0;
    return __builtin_complex(__imag__ z, __real__ z);
}

_Complex double SELF(dflip)(int k, _Complex double z, int m)
{
    if (k != 1 || m != 2)
        return 0;
    return __builtin_complex(__imag__ z, __real__ z);
}
