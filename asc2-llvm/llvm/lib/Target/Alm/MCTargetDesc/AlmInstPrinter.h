//===-- AlmInstPrinter.h - Alm instruction printer --------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The class that prints an instruction in the syntax of `asa`.

#ifndef LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMINSTPRINTER_H
#define LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMINSTPRINTER_H

#include "llvm/MC/MCInstPrinter.h"

namespace llvm {

class AlmInstPrinter : public MCInstPrinter {
public:
  AlmInstPrinter(const MCAsmInfo &MAI, const MCInstrInfo &MII,
                 const MCRegisterInfo &MRI)
      : MCInstPrinter(MAI, MII, MRI) {}

  void printRegName(raw_ostream &O, MCRegister Reg) override;
  void printInst(const MCInst *MI, uint64_t Address, StringRef Annot,
                 const MCSubtargetInfo &STI, raw_ostream &O) override;

  // TableGen writes these from the syntax of each instruction in
  // AlmInstrInfo.td.
  std::pair<const char *, uint64_t>
  getMnemonic(const MCInst &MI) const override;
  void printInstruction(const MCInst *MI, uint64_t Address, raw_ostream &O);
  static const char *getRegisterName(MCRegister Reg);

private:
  // The printers of the operands, which the tables call by these names.
  void printOperand(const MCInst *MI, unsigned OpNo, raw_ostream &O);
  void printMemOperand(const MCInst *MI, unsigned OpNo, raw_ostream &O);
  void printTarget(const MCInst *MI, uint64_t Address, unsigned OpNo,
                   raw_ostream &O);
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMINSTPRINTER_H
