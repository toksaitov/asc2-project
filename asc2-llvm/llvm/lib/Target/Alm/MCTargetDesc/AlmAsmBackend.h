//===-- AlmAsmBackend.h - Alm fixups ----------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The back end of the assembler: the fixups, the padding of code, and the
// check that each instruction the parser writes starts at a multiple of 4
// bytes in its section.

#ifndef LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMASMBACKEND_H
#define LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMASMBACKEND_H

#include "llvm/ADT/SmallVector.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/Support/SMLoc.h"
#include "llvm/TargetParser/Triple.h"

namespace llvm {

class AlmAsmBackend : public MCAsmBackend {
  Triple::OSType OSType;

  // An instruction of the source: its fragment, its offset in the fragment
  // and its line. The offset of the fragment is known only after layout.
  struct Instruction {
    const MCFragment *Fragment;
    uint64_t Offset;
    SMLoc Loc;
  };
  SmallVector<Instruction, 0> Instructions;

public:
  AlmAsmBackend(Triple::OSType OSType)
      : MCAsmBackend(llvm::endianness::little), OSType(OSType) {}

  std::unique_ptr<MCObjectTargetWriter>
  createObjectTargetWriter() const override;

  MCFixupKindInfo getFixupKindInfo(MCFixupKind Kind) const override;

  std::optional<bool> evaluateFixup(const MCFragment &F, MCFixup &Fixup,
                                    MCValue &Target, uint64_t &Value) override;

  void applyFixup(const MCFragment &F, const MCFixup &Fixup,
                  const MCValue &Target, uint8_t *Data, uint64_t Value,
                  bool IsResolved) override;

  bool writeNopData(raw_ostream &OS, uint64_t Count,
                    const MCSubtargetInfo *STI) const override;

  // The parser records each instruction it writes, and `finishLayout`
  // reports one that does not start at a multiple of 4 bytes.
  void addInstruction(const MCFragment *F, uint64_t Offset, SMLoc Loc) {
    Instructions.push_back({F, Offset, Loc});
  }
  bool finishLayout() const override;
};

} // end namespace llvm

#endif
