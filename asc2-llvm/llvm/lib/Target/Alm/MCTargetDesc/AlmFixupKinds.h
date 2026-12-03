//===-- AlmFixupKinds.h - Alm fixup kinds -----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The kinds of fixups, one for each relocation of Alm. A fixup marks a field
// whose value is a label that the encoder does not know yet. The three below
// are fields of an instruction: its upper 16 bits, at offset 0 of the
// instruction, as `asa` places the relocation. A 32-bit word of data is
// LLVM's own `FK_Data_4`, and becomes `R_ALM_32`.

#ifndef LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMFIXUPKINDS_H
#define LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMFIXUPKINDS_H

#include "llvm/MC/MCFixup.h"

namespace llvm {
namespace Alm {

enum Fixups {
  // The immediate value of `li`: the lower 16 bits of the address,
  // `R_ALM_LO16`.
  fixup_alm_lo16 = FirstTargetFixupKind,

  // The immediate value of `lih`: the upper 16 bits, `R_ALM_HI16`.
  fixup_alm_hi16,

  // The distance of a jump or a call in instructions, from the instruction
  // to its target, in 16 bits with a sign: `R_ALM_REL16`.
  fixup_alm_rel16,

  LastTargetFixupKind,
  NumTargetFixupKinds = LastTargetFixupKind - FirstTargetFixupKind
};

} // end namespace Alm
} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMFIXUPKINDS_H
