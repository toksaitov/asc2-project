//===-- AlmMCCodeEmitter.cpp - Alm instruction encoder ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The encoder, which writes the four bytes of an instruction.

#include "MCTargetDesc/AlmFixupKinds.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/Support/EndianStream.h"

using namespace llvm;

#define DEBUG_TYPE "mccodeemitter"

namespace {

class AlmMCCodeEmitter : public MCCodeEmitter {
  MCContext &Ctx;

  // TableGen writes this function from the fields of each instruction in
  // AlmInstrInfo.td. It calls the three functions after it for the values of
  // the operands.
  uint64_t getBinaryCodeForInstr(const MCInst &MI,
                                 SmallVectorImpl<MCFixup> &Fixups,
                                 const MCSubtargetInfo &STI) const;

  unsigned getMachineOpValue(const MCInst &MI, const MCOperand &MO,
                             SmallVectorImpl<MCFixup> &Fixups,
                             const MCSubtargetInfo &STI) const;
  unsigned getMemOpValue(const MCInst &MI, unsigned OpNo,
                         SmallVectorImpl<MCFixup> &Fixups,
                         const MCSubtargetInfo &STI) const;
  unsigned getTargetOpValue(const MCInst &MI, unsigned OpNo,
                            SmallVectorImpl<MCFixup> &Fixups,
                            const MCSubtargetInfo &STI) const;

  // A label in an operand is a fixup at the start of the instruction, and
  // the field holds zero until the fixup fills it.
  void addFixup(SmallVectorImpl<MCFixup> &Fixups, const MCExpr *Expr,
                unsigned Kind, bool IsPCRel = false) const {
    Fixups.push_back(MCFixup::create(0, Expr, MCFixupKind(Kind), IsPCRel));
  }

public:
  AlmMCCodeEmitter(MCContext &Ctx) : Ctx(Ctx) {}

  void encodeInstruction(const MCInst &MI, SmallVectorImpl<char> &CB,
                         SmallVectorImpl<MCFixup> &Fixups,
                         const MCSubtargetInfo &STI) const override;
};

} // end anonymous namespace

// An instruction is one 32-bit word, stored with its low byte first.
void AlmMCCodeEmitter::encodeInstruction(const MCInst &MI,
                                         SmallVectorImpl<char> &CB,
                                         SmallVectorImpl<MCFixup> &Fixups,
                                         const MCSubtargetInfo &STI) const {
  uint32_t Word = getBinaryCodeForInstr(MI, Fixups, STI);
  support::endian::write(CB, Word, llvm::endianness::little);
}

// A register is its number, and an immediate value its low 16 bits. A label
// is the value of `li`, whose lower half `R_ALM_LO16` fills, or of `lih`,
// whose upper half `R_ALM_HI16` fills: `li label r0` is the two of them.
unsigned AlmMCCodeEmitter::getMachineOpValue(const MCInst &MI,
                                             const MCOperand &MO,
                                             SmallVectorImpl<MCFixup> &Fixups,
                                             const MCSubtargetInfo &STI) const {
  if (MO.isReg())
    return Ctx.getRegisterInfo()->getEncodingValue(MO.getReg());
  if (MO.isImm())
    return MO.getImm() & 0xffff;

  switch (MI.getOpcode()) {
  case Alm::LI:
    addFixup(Fixups, MO.getExpr(), Alm::fixup_alm_lo16);
    return 0;
  case Alm::LIH:
    addFixup(Fixups, MO.getExpr(), Alm::fixup_alm_hi16);
    return 0;
  }

  Ctx.reportError(MI.getLoc(), "a label is the value of 'li', a jump or a "
                               "call, and of no other instruction");
  return 0;
}

// Memory is 20 bits: the number of the register above the displacement.
unsigned AlmMCCodeEmitter::getMemOpValue(const MCInst &MI, unsigned OpNo,
                                         SmallVectorImpl<MCFixup> &Fixups,
                                         const MCSubtargetInfo &STI) const {
  unsigned Base =
      Ctx.getRegisterInfo()->getEncodingValue(MI.getOperand(OpNo).getReg());
  const MCOperand &MO = MI.getOperand(OpNo + 1);
  if (!MO.isImm()) {
    Ctx.reportError(MI.getLoc(), "a displacement is a number, not a label");
    return Base << 16;
  }

  return (Base << 16) | (MO.getImm() & 0xffff);
}

// The CPU counts the distance of a jump in instructions of four bytes. A
// label is a fixup relative to the instruction, `R_ALM_REL16`.
unsigned AlmMCCodeEmitter::getTargetOpValue(const MCInst &MI, unsigned OpNo,
                                            SmallVectorImpl<MCFixup> &Fixups,
                                            const MCSubtargetInfo &STI) const {
  const MCOperand &MO = MI.getOperand(OpNo);
  if (MO.isImm())
    return (MO.getImm() >> 2) & 0xffff;

  addFixup(Fixups, MO.getExpr(), Alm::fixup_alm_rel16, /*IsPCRel=*/true);
  return 0;
}

#include "AlmGenMCCodeEmitter.inc"

MCCodeEmitter *llvm::createAlmMCCodeEmitter(const MCInstrInfo &MCII,
                                            MCContext &Ctx) {
  return new AlmMCCodeEmitter(Ctx);
}
