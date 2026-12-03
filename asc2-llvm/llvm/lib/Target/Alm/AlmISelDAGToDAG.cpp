//===-- AlmISelDAGToDAG.cpp - Alm instruction selector ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The instruction selector, the pass that `createAlmISelDag` of Alm.h makes.
// It replaces each operation of the selection DAG with an instruction of
// Alm. TableGen writes most of it from the patterns in AlmPatterns.td; here
// is what a pattern cannot say.

#include "Alm.h"
#include "AlmTargetMachine.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "llvm/CodeGen/SelectionDAGISel.h"
#include "llvm/IR/IntrinsicsAlm.h"

using namespace llvm;

#define DEBUG_TYPE "alm-isel"
#define PASS_NAME "Alm DAG->DAG Pattern Instruction Selection"

namespace {

class AlmDAGToDAGISel : public SelectionDAGISel {
public:
  AlmDAGToDAGISel(AlmTargetMachine &TM, CodeGenOptLevel OptLevel)
      : SelectionDAGISel(TM, OptLevel) {}

private:
#include "AlmGenDAGISel.inc"

  void Select(SDNode *N) override;

  bool SelectAddr(SDValue Addr, SDValue &Base, SDValue &Disp);

  bool SelectInlineAsmMemoryOperand(const SDValue &Op,
                                    InlineAsm::ConstraintCode ConstraintID,
                                    std::vector<SDValue> &OutOps) override;
};

class AlmDAGToDAGISelLegacy : public SelectionDAGISelLegacy {
public:
  static char ID;
  AlmDAGToDAGISelLegacy(AlmTargetMachine &TM, CodeGenOptLevel OptLevel)
      : SelectionDAGISelLegacy(
            ID, std::make_unique<AlmDAGToDAGISel>(TM, OptLevel)) {}
};

} // end anonymous namespace

char AlmDAGToDAGISelLegacy::ID;

INITIALIZE_PASS(AlmDAGToDAGISelLegacy, DEBUG_TYPE, PASS_NAME, false, false)

FunctionPass *llvm::createAlmISelDag(AlmTargetMachine &TM,
                                     CodeGenOptLevel OptLevel) {
  return new AlmDAGToDAGISelLegacy(TM, OptLevel);
}

// An address as the two operands of a load or a store: a register and a
// distance of 16 bits with a sign. A local variable is a place in the frame
// and a distance of zero, `base + number` is taken apart when the number
// fits, and any other address is computed into a register.
bool AlmDAGToDAGISel::SelectAddr(SDValue Addr, SDValue &Base, SDValue &Disp) {
  SDLoc DL(Addr);
  int64_t Offset = 0;
  Base = Addr;

  if (CurDAG->isBaseWithConstantOffset(Addr)) {
    int64_t C = cast<ConstantSDNode>(Addr.getOperand(1))->getSExtValue();
    if (isInt<16>(C)) {
      Base = Addr.getOperand(0);
      Offset = C;
    }
  }

  if (auto *FI = dyn_cast<FrameIndexSDNode>(Base))
    Base = CurDAG->getTargetFrameIndex(FI->getIndex(), MVT::i32);
  Disp = CurDAG->getSignedTargetConstant(Offset, DL, MVT::i32);
  return true;
}

// The operand `m` of inline assembly is memory that an instruction of the
// program's text names, so it has the same two parts.
bool AlmDAGToDAGISel::SelectInlineAsmMemoryOperand(
    const SDValue &Op, InlineAsm::ConstraintCode ConstraintID,
    std::vector<SDValue> &OutOps) {
  if (ConstraintID != InlineAsm::ConstraintCode::m)
    return true;

  SDValue Base, Disp;
  SelectAddr(Op, Base, Disp);
  OutOps.push_back(Base);
  OutOps.push_back(Disp);
  return false;
}

void AlmDAGToDAGISel::Select(SDNode *N) {
  if (N->isMachineOpcode()) {
    N->setNodeId(-1);
    return;
  }

  // `dotm` of the array: the three sums go in and come out through `r0`,
  // `r1` and `r2`, glued to the instruction so that nothing comes between.
  if (N->getOpcode() == ISD::INTRINSIC_W_CHAIN &&
      N->getConstantOperandVal(1) == Intrinsic::alm_dotm) {
    SDLoc DL(N);
    const Register Regs[] = {Alm::R0, Alm::R1, Alm::R2};
    SDValue Chain = N->getOperand(0);
    SDValue Glue;
    for (unsigned I = 0; I < 3; ++I) {
      Chain = CurDAG->getCopyToReg(Chain, DL, Regs[I], N->getOperand(2 + I),
                                   Glue);
      Glue = Chain.getValue(1);
    }
    SDNode *Dotm = CurDAG->getMachineNode(Alm::DOTM3, DL, MVT::Other,
                                          MVT::Glue, {Chain, Glue});
    Chain = SDValue(Dotm, 0);
    Glue = SDValue(Dotm, 1);
    for (unsigned I = 0; I < 3; ++I) {
      SDValue Sum = CurDAG->getCopyFromReg(Chain, DL, Regs[I], MVT::i32, Glue);
      Chain = Sum.getValue(1);
      Glue = Sum.getValue(2);
      ReplaceUses(SDValue(N, I), Sum);
    }
    ReplaceUses(SDValue(N, 3), Chain);
    CurDAG->RemoveDeadNode(N);
    return;
  }

  // The address of a local variable, used as a value: `&x`. A frame index
  // that is a target node already, as the operand of a lifetime marker, is
  // no value and stays as it is.
  if (N->getOpcode() == ISD::FrameIndex) {
    int FI = cast<FrameIndexSDNode>(N)->getIndex();
    SDValue Base = CurDAG->getTargetFrameIndex(FI, MVT::i32);
    SDValue Disp = CurDAG->getTargetConstant(0, SDLoc(N), MVT::i32);
    CurDAG->SelectNodeTo(N, Alm::LEA, MVT::i32, Base, Disp);
    return;
  }

  SelectCode(N);
}
