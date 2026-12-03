//===-- AlmTargetMachine.h - Alm code generator -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The code generator for Alm: the data layout, the object file format, the
// subtarget that every function is compiled with, and the pipeline of
// passes from LLVM's intermediate representation to assembly.

#ifndef LLVM_LIB_TARGET_ALM_ALMTARGETMACHINE_H
#define LLVM_LIB_TARGET_ALM_ALMTARGETMACHINE_H

#include "AlmSubtarget.h"
#include "llvm/Analysis/TargetTransformInfo.h"
#include "llvm/CodeGen/CodeGenTargetMachineImpl.h"
#include "llvm/IR/Function.h"
#include "llvm/Target/TargetLoweringObjectFile.h"
#include <memory>
#include <optional>

namespace llvm {

class AlmTargetMachine : public CodeGenTargetMachineImpl {
  std::unique_ptr<TargetLoweringObjectFile> TLOF;
  AlmSubtarget Subtarget;

public:
  AlmTargetMachine(const Target &T, const Triple &TT, StringRef CPU,
                   StringRef FS, const TargetOptions &Options,
                   std::optional<Reloc::Model> RM,
                   std::optional<CodeModel::Model> CM, CodeGenOptLevel OL,
                   bool JIT);
  ~AlmTargetMachine() override;

  const AlmSubtarget *getSubtargetImpl(const Function &F) const override {
    return &Subtarget;
  }

  TargetPassConfig *createPassConfig(PassManagerBase &PM) override;

  TargetLoweringObjectFile *getObjFileLowering() const override {
    return TLOF.get();
  }

  MachineFunctionInfo *
  createMachineFunctionInfo(BumpPtrAllocator &Allocator, const Function &F,
                            const TargetSubtargetInfo *STI) const override;

  // What the operations of the target cost, for the optimizer
  // (AlmTargetTransformInfo.h).
  TargetTransformInfo getTargetTransformInfo(const Function &F) const override;
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_ALMTARGETMACHINE_H
