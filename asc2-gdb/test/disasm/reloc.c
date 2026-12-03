/* The relocation fixture: an object file that is never linked, in which
   GDB finds `counter` and the lines of `second` only by applying the
   relocations of the debug information.  Both sit past the start of their
   sections, so an address read without its relocation is wrong.

   This file is part of the Alm port of GDB.  SPDX-License-Identifier:
   GPL-3.0-or-later  */

int first = 1;
int counter = 7;

int
twice (int x)
{
  return x * 2;
}

int
second (int x)
{
  counter += twice (x);
  return counter;
}
