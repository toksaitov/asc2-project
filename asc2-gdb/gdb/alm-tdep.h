/* Target-dependent definitions of Alm, the instruction set of the
   Almurut II SoC, for GDB.

   This file is part of the Alm port of GDB.  It is free software under
   the GNU General Public License, version 3 or later, as GDB is; see
   COPYING3.  SPDX-License-Identifier: GPL-3.0-or-later  */

#ifndef GDB_ALM_TDEP_H
#define GDB_ALM_TDEP_H

#include "gdbarch.h"

/* What the target description gave beyond the core registers.  A server
   that sends only the core feature has neither.  */

struct alm_gdbarch_tdep : gdbarch_tdep_base
{
  /* The control registers and `ksp', from org.asc2.alm.sys.  */
  bool has_sys = false;

  /* The registers of the dot-product unit, from org.asc2.alm.dot.  */
  bool has_dot = false;
};

/* The registers by the numbers of the debug interface
   (asc2-tools/gdbstub/debug-interface.md), which are GDB's numbers, the
   numbers of the remote protocol and the DWARF numbers at once.  The
   numbers between the three features name no register.  */

enum alm_regnum
{
  /* org.asc2.alm.core: the ones that `g' and `G' carry.  `sp' is the
     stack pointer of the mode in effect, and `ip' the address of the next
     instruction.  */
  ALM_R0_REGNUM = 0,
  ALM_R1_REGNUM = 1,
  ALM_R3_REGNUM = 3,
  ALM_R4_REGNUM = 4,
  ALM_R7_REGNUM = 7,
  ALM_FP_REGNUM = 8,
  ALM_SP_REGNUM = 9,
  ALM_LR_REGNUM = 10,
  ALM_IP_REGNUM = 11,
  ALM_FLAGS_REGNUM = 12,
  ALM_NUM_CORE_REGS = 13,

  /* org.asc2.alm.sys: `cr0' to `cr8', then the kernel's stack pointer.
     `cr1' holds the resume address of a trap, `cr4' the flags before it,
     and `cr6' the stack pointer of user mode.  */
  ALM_CR0_REGNUM = 16,
  ALM_CR1_REGNUM = 17,
  ALM_CR4_REGNUM = 20,
  ALM_CR6_REGNUM = 22,
  ALM_CR8_REGNUM = 24,
  ALM_KSP_REGNUM = 25,

  /* org.asc2.alm.dot: the weights `w0' to `w2' and the inputs `x0' to
     `x2'; 35 and 39 are kept for a fourth row.  */
  ALM_W0_REGNUM = 32,
  ALM_X0_REGNUM = 36,
  ALM_DOT_ROWS = 3,

  ALM_NUM_REGS = 39
};

/* The flag of user mode in `flags', CPU_FLAG_U of asc.h.  */

#define ALM_FLAG_U 0x20

#endif /* GDB_ALM_TDEP_H */
