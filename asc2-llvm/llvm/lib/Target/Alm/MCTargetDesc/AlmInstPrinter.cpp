//===-- AlmInstPrinter.cpp - Alm instruction printer ------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The printing of instructions and their operands in the syntax of `asa`: the
// mnemonic, then the operands with spaces between them.

#include "MCTargetDesc/AlmInstPrinter.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

#define DEBUG_TYPE "asm-printer"

#include "AlmGenAsmWriter.inc"

void AlmInstPrinter::printRegName(raw_ostream &O, MCRegister Reg) {
  O << getRegisterName(Reg);
}

void AlmInstPrinter::printInst(const MCInst *MI, uint64_t Address,
                               StringRef Annot, const MCSubtargetInfo &STI,
                               raw_ostream &O) {
  printInstruction(MI, Address, O);
  printAnnotation(O, Annot);
}

// A register by its name, a number in decimal or, when the tool is asked for
// it, in hexadecimal, and a label by its name.
void AlmInstPrinter::printOperand(const MCInst *MI, unsigned OpNo,
                                  raw_ostream &O) {
  const MCOperand &Op = MI->getOperand(OpNo);

  if (Op.isReg()) {
    printRegName(O, Op.getReg());
  } else if (Op.isImm()) {
    O << formatImm(Op.getImm());
  } else {
    assert(Op.isExpr() && "An operand is a register, a number or a label");
    MAI.printExpr(O, *Op.getExpr());
  }
}

// Memory as the displacement and the register in parentheses: `8(fp)`.
void AlmInstPrinter::printMemOperand(const MCInst *MI, unsigned OpNo,
                                     raw_ostream &O) {
  printOperand(MI, OpNo + 1, O);
  O << '(';
  printOperand(MI, OpNo, O);
  O << ')';
}

// The target of a jump as its distance from the jump in bytes. A tool that
// knows where the instruction is, as a disassembler does, asks for the
// address of the target instead.
void AlmInstPrinter::printTarget(const MCInst *MI, uint64_t Address,
                                 unsigned OpNo, raw_ostream &O) {
  const MCOperand &Op = MI->getOperand(OpNo);

  if (Op.isImm() && PrintBranchImmAsAddress)
    O << formatHex((Address + (uint64_t)Op.getImm()) & 0xffffffff);
  else
    printOperand(MI, OpNo, O);
}
