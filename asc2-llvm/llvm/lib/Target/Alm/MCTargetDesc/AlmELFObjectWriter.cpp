//===-- AlmELFObjectWriter.cpp - Alm ELF relocations ------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The choice of the ELF relocation for a fixup. The relocations are those of
// `asc.h`, and each record carries its addend.

#include "MCTargetDesc/AlmFixupKinds.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/MCValue.h"

using namespace llvm;

namespace {

class AlmELFObjectWriter : public MCELFObjectTargetWriter {
public:
  AlmELFObjectWriter(uint8_t OSABI)
      : MCELFObjectTargetWriter(/*Is64Bit=*/false, OSABI, ELF::EM_ALM,
                                /*HasRelocationAddend=*/true) {}

protected:
  unsigned getRelocType(const MCFixup &Fixup, const MCValue &Target,
                        bool IsPCRel) const override;
  bool needsRelocateWithSymbol(const MCValue &Val,
                               unsigned Type) const override;
};

} // end anonymous namespace

// The backend has refused the fixups that have no relocation.
unsigned AlmELFObjectWriter::getRelocType(const MCFixup &Fixup,
                                          const MCValue &Target,
                                          bool IsPCRel) const {
  switch (unsigned(Fixup.getKind())) {
  case FK_Data_4:
    return ELF::R_ALM_32;
  case Alm::fixup_alm_lo16:
    return ELF::R_ALM_LO16;
  case Alm::fixup_alm_hi16:
    return ELF::R_ALM_HI16;
  case Alm::fixup_alm_rel16:
    return ELF::R_ALM_REL16;
  default:
    return ELF::R_ALM_NONE;
  }
}

// A relocation names the label, as `asa` writes it, and not its section with
// the label's offset. A temporary label of the compiler, as `.LBB0_1`, is not
// in the symbol table, so its section stands for it.
bool AlmELFObjectWriter::needsRelocateWithSymbol(const MCValue &Val,
                                                 unsigned Type) const {
  const MCSymbol *Sym = Val.getAddSym();
  return Sym && !Sym->isTemporary();
}

std::unique_ptr<MCObjectTargetWriter>
llvm::createAlmELFObjectWriter(uint8_t OSABI) {
  return std::make_unique<AlmELFObjectWriter>(OSABI);
}
