//===-- AlmMCInstLower.h - Alm MachineInstr to MCInst -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The class that turns a machine instruction of the code generator into an
// instruction of the assembler, which the printer prints and the encoder
// encodes.

#ifndef LLVM_LIB_TARGET_ALM_ALMMCINSTLOWER_H
#define LLVM_LIB_TARGET_ALM_ALMMCINSTLOWER_H

#include "llvm/Support/Compiler.h"

namespace llvm {

class AsmPrinter;
class MCContext;
class MCInst;
class MCOperand;
class MCSymbol;
class MachineInstr;
class MachineOperand;

class AlmMCInstLower {
  MCContext &Ctx;
  AsmPrinter &Printer;

  MCOperand lowerSymbolOperand(const MachineOperand &MO, MCSymbol *Sym) const;

public:
  AlmMCInstLower(MCContext &Ctx, AsmPrinter &Printer)
      : Ctx(Ctx), Printer(Printer) {}

  // False for an operand that has no place in the instruction, as an
  // implicit register or the mask of the registers a call keeps.
  bool lowerOperand(const MachineOperand &MO, MCOperand &MCOp) const;
  void lower(const MachineInstr *MI, MCInst &OutMI) const;
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_ALMMCINSTLOWER_H
