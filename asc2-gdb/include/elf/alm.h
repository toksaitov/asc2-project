/* The ELF relocations of Alm, the instruction set of the Almurut II SoC.

   This file is part of the Alm port of BFD.  It is free software under
   the GNU General Public License, version 3 or later, as BFD is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#ifndef _ELF_ALM_H
#define _ELF_ALM_H

#include "elf/reloc-macros.h"

/* The numbers are ELF_RELOC_ALM_* of asc2-emulated/asc.h.  Each entry is
   RELA: S is the symbol, A the addend in the entry and P the address of
   the word that is changed.  */
START_RELOC_NUMBERS (elf_alm_reloc_type)
  RELOC_NUMBER (R_ALM_NONE, 0)		/* Nothing.  */
  RELOC_NUMBER (R_ALM_32, 1)		/* A word of data: S + A.  */
  RELOC_NUMBER (R_ALM_LO16, 2)		/* Bits 31:16 of `li': S + A, low half.  */
  RELOC_NUMBER (R_ALM_HI16, 3)		/* Bits 31:16 of `lih': S + A, high half.  */
  RELOC_NUMBER (R_ALM_REL16, 4)		/* Bits 31:16 of a jump: (S + A - P) / 4.  */
END_RELOC_NUMBERS (R_ALM_max)

#endif /* _ELF_ALM_H */
