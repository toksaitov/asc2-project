/* The functions that the two halves of the joint test share. gcc.c is
   compiled by alm-elf-gcc and clang.c by clang, both at -O2 with
   -mlong-calls, and pad.s lies between them in the image, so that every
   call from one half to the other is farther than a call by name reaches.
   Under the GNU General Public License v3 or later, as GCC is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

// Defined by clang.c
int c_id(int a);
void c_touch(int *v);
int c_helpers(void);

// Defined by gcc.c
int g_id(int a);
int g_helpers(void);
