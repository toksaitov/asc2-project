//===-- AlmSubtarget.h - Alm subtarget --------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The parts of the code generator that a function of Alm is compiled with:
// the instructions, the registers, the stack frame and the lowering of the
// operations of LLVM. Alm has one model, so every function has the same.

#ifndef LLVM_LIB_TARGET_ALM_ALMSUBTARGET_H
#define LLVM_LIB_TARGET_ALM_ALMSUBTARGET_H

#include "AlmFrameLowering.h"
#include "AlmISelLowering.h"
#include "AlmInstrInfo.h"
#include "AlmSelectionDAGInfo.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include <memory>

#define GET_SUBTARGETINFO_HEADER
#include "AlmGenSubtargetInfo.inc"

namespace llvm {

class AlmSubtarget : public AlmGenSubtargetInfo {
  // The order matters: each part is made from the ones above it.
  AlmInstrInfo InstrInfo;
  AlmFrameLowering FrameLowering;
  AlmTargetLowering TLInfo;
  std::unique_ptr<const AlmSelectionDAGInfo> TSInfo;

  // The features of Alm.td, which ParseSubtargetFeatures sets.
  bool UseLongCalls = false;

public:
  AlmSubtarget(const Triple &TT, StringRef CPU, StringRef FS,
               const TargetMachine &TM);
  ~AlmSubtarget() override;

  // TableGen writes this function from the features of Alm.td.
  void ParseSubtargetFeatures(StringRef CPU, StringRef TuneCPU, StringRef FS);

  // `-mlong-calls`: every call goes through a register.
  bool useLongCalls() const { return UseLongCalls; }

  const AlmInstrInfo *getInstrInfo() const override { return &InstrInfo; }
  const AlmRegisterInfo *getRegisterInfo() const override {
    return &InstrInfo.getRegisterInfo();
  }
  const AlmFrameLowering *getFrameLowering() const override {
    return &FrameLowering;
  }
  const AlmTargetLowering *getTargetLowering() const override {
    return &TLInfo;
  }
  const SelectionDAGTargetInfo *getSelectionDAGInfo() const override {
    return TSInfo.get();
  }
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_ALMSUBTARGET_H
