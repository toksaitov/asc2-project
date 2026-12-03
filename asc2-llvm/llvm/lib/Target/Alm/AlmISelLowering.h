//===-- AlmISelLowering.h - Alm DAG lowering --------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The class that tells LLVM which operations Alm has, and that rewrites the
// others into operations it has: calls and returns by the calling
// convention, comparisons through the flags, addresses, and what `va_start`,
// `__builtin_return_address` and `__builtin_setjmp` need.

#ifndef LLVM_LIB_TARGET_ALM_ALMISELLOWERING_H
#define LLVM_LIB_TARGET_ALM_ALMISELLOWERING_H

#include "llvm/CodeGen/SelectionDAG.h"
#include "llvm/CodeGen/TargetLowering.h"
#include "llvm/Support/KnownBits.h"

namespace llvm {

class AlmSubtarget;

// The conditions of a jump and of a `set` instruction, with the numbers of
// `cpu_cond_code` in `asc.h`: the low 4 bits of the opcode.
namespace AlmCC {
enum CondCode {
  E = 0,  // equal
  NE = 1, // not equal
  L = 2,  // less, with a sign
  GE = 3, // greater or equal, with a sign
  LE = 4, // less or equal, with a sign
  G = 5,  // greater, with a sign
  B = 6,  // below, without a sign
  AE = 7, // above or equal, without a sign
  BE = 8, // below or equal, without a sign
  A = 9   // above, without a sign
};
} // end namespace AlmCC

class AlmTargetLowering : public TargetLowering {
  const AlmSubtarget &Subtarget;

public:
  // The stack is aligned to 4 bytes at a call. The prologue aligns the
  // locals further only when the function may realign its frame
  // (AlmFrameLowering), so the selector counts on 4 bytes and no more,
  // whatever alignment the type of a local asks.
  void computeKnownBitsForStackObjectPointer(KnownBits &Known,
                                             const MachineFunction &MF,
                                             Align Alignment) const override {
    Known.Zero.setLowBits(Log2(std::min(Alignment, Align(4))));
  }
  AlmTargetLowering(const TargetMachine &TM, const AlmSubtarget &STI);

  SDValue LowerOperation(SDValue Op, SelectionDAG &DAG) const override;

  MachineBasicBlock *
  EmitInstrWithCustomInserter(MachineInstr &MI,
                              MachineBasicBlock *MBB) const override;

  void AdjustInstrPostInstrSelection(MachineInstr &MI,
                                     SDNode *Node) const override;

  // The type of a truth value: a word of 0 or 1, and for a vector, which
  // the vectorizers of LLVM may make and the legalizer takes apart, a
  // vector of words.
  EVT getSetCCResultType(const DataLayout &DL, LLVMContext &Context,
                         EVT VT) const override;

  // What the optimizer asks about the machine.
  bool isLegalAddressingMode(const DataLayout &DL, const AddrMode &AM,
                             Type *Ty, unsigned AddrSpace,
                             Instruction *I = nullptr) const override;
  bool isLegalICmpImmediate(int64_t Imm) const override {
    return isInt<16>(Imm);
  }
  bool isLegalAddImmediate(int64_t Imm) const override {
    return isInt<16>(Imm);
  }

  // Inline assembly.
  std::pair<unsigned, const TargetRegisterClass *>
  getRegForInlineAsmConstraint(const TargetRegisterInfo *TRI,
                               StringRef Constraint, MVT VT) const override;

private:
  SDValue LowerFormalArguments(SDValue Chain, CallingConv::ID CallConv,
                               bool IsVarArg,
                               const SmallVectorImpl<ISD::InputArg> &Ins,
                               const SDLoc &DL, SelectionDAG &DAG,
                               SmallVectorImpl<SDValue> &InVals) const override;
  SDValue LowerCall(TargetLowering::CallLoweringInfo &CLI,
                    SmallVectorImpl<SDValue> &InVals) const override;
  bool CanLowerReturn(CallingConv::ID CallConv, MachineFunction &MF,
                      bool IsVarArg,
                      const SmallVectorImpl<ISD::OutputArg> &Outs,
                      LLVMContext &Context, const Type *RetTy) const override;
  SDValue LowerReturn(SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
                      const SmallVectorImpl<ISD::OutputArg> &Outs,
                      const SmallVectorImpl<SDValue> &OutVals, const SDLoc &DL,
                      SelectionDAG &DAG) const override;

  SDValue LowerAddress(SDValue Op, SelectionDAG &DAG) const;
  SDValue LowerBR_CC(SDValue Op, SelectionDAG &DAG) const;
  SDValue LowerSETCC(SDValue Op, SelectionDAG &DAG) const;
  SDValue LowerSELECT_CC(SDValue Op, SelectionDAG &DAG) const;
  SDValue LowerVASTART(SDValue Op, SelectionDAG &DAG) const;
  SDValue LowerVAARG(SDValue Op, SelectionDAG &DAG) const;
  SDValue LowerFRAMEADDR(SDValue Op, SelectionDAG &DAG) const;
  SDValue LowerRETURNADDR(SDValue Op, SelectionDAG &DAG) const;
  SDValue LowerEH_SJLJ_SETJMP(SDValue Op, SelectionDAG &DAG) const;
  SDValue LowerEH_SJLJ_LONGJMP(SDValue Op, SelectionDAG &DAG) const;
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_ALMISELLOWERING_H
