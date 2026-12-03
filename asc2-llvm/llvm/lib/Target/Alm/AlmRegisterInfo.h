//===-- AlmRegisterInfo.h - Alm register information ------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The registers of Alm as the code generator sees them: the ones a function
// keeps for its caller, the ones it never allocates, and the slots of the
// stack frame that an instruction names by a frame index until the frame is
// laid out.

#ifndef LLVM_LIB_TARGET_ALM_ALMREGISTERINFO_H
#define LLVM_LIB_TARGET_ALM_ALMREGISTERINFO_H

#define GET_REGINFO_HEADER
#include "AlmGenRegisterInfo.inc"

namespace llvm {

class AlmRegisterInfo : public AlmGenRegisterInfo {
public:
  AlmRegisterInfo();

  const MCPhysReg *getCalleeSavedRegs(const MachineFunction *MF) const override;
  const uint32_t *getCallPreservedMask(const MachineFunction &MF,
                                       CallingConv::ID CC) const override;
  BitVector getReservedRegs(const MachineFunction &MF) const override;

  // A slot farther from `fp` than a displacement reaches is addressed through
  // a register that the scavenger finds after the allocation.
  bool requiresRegisterScavenging(const MachineFunction &MF) const override {
    return true;
  }
  bool requiresFrameIndexScavenging(const MachineFunction &MF) const override {
    return true;
  }

  bool eliminateFrameIndex(MachineBasicBlock::iterator II, int SPAdj,
                           unsigned FIOperandNum,
                           RegScavenger *RS = nullptr) const override;

  Register getFrameRegister(const MachineFunction &MF) const override;
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_ALMREGISTERINFO_H
