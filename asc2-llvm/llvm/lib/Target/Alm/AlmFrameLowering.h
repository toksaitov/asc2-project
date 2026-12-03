//===-- AlmFrameLowering.h - Alm stack frames -------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The stack frame of a function of Alm, as asc2-tcc/Readme.md lays it out:
//
//     8(fp) the first argument, then the others above it
//     4(fp) the return address
//     0(fp) the caller's fp
//    -4(fp)   the locals, the registers that the function keeps for its
//             caller, and the spills, down to sp
//
// Every function has the frame pointer, so a frame can be walked from `fp`.
// The stack is kept in 4-byte words. The arguments, the saved registers and
// the slot of the register scavenger are at fixed distances from `fp`, and
// so are the locals and the spills of most functions. A function with a
// local aligned to more than 4 bytes rounds `sp` down to that alignment, so
// its locals and spills are at no fixed distance from `fp`: it reaches them
// from `sp`, or from `r7` when it also moves `sp` for an object of variable
// size (getFrameIndexReference).

#ifndef LLVM_LIB_TARGET_ALM_ALMFRAMELOWERING_H
#define LLVM_LIB_TARGET_ALM_ALMFRAMELOWERING_H

#include "llvm/ADT/SmallVector.h"
#include "llvm/CodeGen/TargetFrameLowering.h"
#include "llvm/Support/TypeSize.h"

namespace llvm {

class AlmSubtarget;

class AlmFrameLowering : public TargetFrameLowering {
protected:
  bool hasFPImpl(const MachineFunction &MF) const override { return true; }

public:
  explicit AlmFrameLowering(const AlmSubtarget &STI);

  bool hasBP(const MachineFunction &MF) const;

  void emitPrologue(MachineFunction &MF, MachineBasicBlock &MBB) const override;
  void emitEpilogue(MachineFunction &MF, MachineBasicBlock &MBB) const override;

  StackOffset getFrameIndexReference(const MachineFunction &MF, int FI,
                                     Register &FrameReg) const override;
  DwarfFrameBase getDwarfFrameBase(const MachineFunction &MF) const override;
  void getDwarfFrameBaseGaps(
      const MachineFunction &MF,
      SmallVectorImpl<std::pair<const MCSymbol *, const MCSymbol *>> &Gaps)
      const override;

  void determineCalleeSaves(MachineFunction &MF, BitVector &SavedRegs,
                            RegScavenger *RS = nullptr) const override;

  bool hasReservedCallFrame(const MachineFunction &MF) const override;
  MachineBasicBlock::iterator
  eliminateCallFramePseudoInstr(MachineFunction &MF, MachineBasicBlock &MBB,
                                MachineBasicBlock::iterator I) const override;

  bool allocateScavengingFrameIndexesNearIncomingSP(
      const MachineFunction &MF) const override {
    return true;
  }
  void processFunctionBeforeFrameFinalized(
      MachineFunction &MF, RegScavenger *RS = nullptr) const override;

  void orderFrameObjects(const MachineFunction &MF,
                         SmallVectorImpl<int> &ObjectsToAllocate) const override;
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_ALMFRAMELOWERING_H
