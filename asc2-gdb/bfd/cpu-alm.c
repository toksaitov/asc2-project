/* BFD support for Alm, the instruction set of the Almurut II SoC.

   This file is part of the Alm port of BFD.  It is free software under
   the GNU General Public License, version 3 or later, as BFD is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#include "sysdep.h"
#include "bfd.h"
#include "libbfd.h"

/* A word is 32 bits, an address is 32 bits, a byte is 8 bits, and an
   instruction is one word, so code sections are aligned to 4 bytes.  */

const bfd_arch_info_type bfd_alm_arch =
{
  32, 32, 8, bfd_arch_alm, bfd_mach_alm, "alm", "alm",
  2, true, bfd_default_compatible, bfd_default_scan,
  bfd_arch_default_fill, NULL, 0
};
