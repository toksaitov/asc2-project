//===-- AlmMachineFunctionInfo.h - Alm function information -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// What the code generator keeps for one function while it compiles it.

#ifndef LLVM_LIB_TARGET_ALM_ALMMACHINEFUNCTIONINFO_H
#define LLVM_LIB_TARGET_ALM_ALMMACHINEFUNCTIONINFO_H

#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/CodeGen/MachineFunction.h"

namespace llvm {

class AlmMachineFunctionInfo : public MachineFunctionInfo {
  // The place on the stack of the first argument that has no name, in a
  // function with `...`. `va_start` takes its address.
  int VarArgsFrameIndex = 0;

  // The register scavenger's slots next to `fp`, none when the frame is
  // small enough (AlmFrameLowering::processFunctionBeforeFrameFinalized).
  SmallVector<int, 2> ScavengingFrameIndices;

  // The code of each `__builtin_longjmp` after its load of `sp`, from a label
  // to a label, or to the end of the function when the second is null
  // (AlmAsmPrinter::emitLongjmp).
  SmallVector<std::pair<const MCSymbol *, const MCSymbol *>, 1> FrameBaseGaps;

public:
  AlmMachineFunctionInfo(const Function &F, const TargetSubtargetInfo *STI) {}

  MachineFunctionInfo *
  clone(BumpPtrAllocator &Allocator, MachineFunction &DestMF,
        const DenseMap<MachineBasicBlock *, MachineBasicBlock *> &Src2DstMBB)
      const override {
    return DestMF.cloneInfo<AlmMachineFunctionInfo>(*this);
  }

  int getVarArgsFrameIndex() const { return VarArgsFrameIndex; }
  void setVarArgsFrameIndex(int Index) { VarArgsFrameIndex = Index; }

  bool isScavengingFrameIndex(int Index) const {
    return is_contained(ScavengingFrameIndices, Index);
  }
  void addScavengingFrameIndex(int Index) {
    ScavengingFrameIndices.push_back(Index);
  }

  ArrayRef<std::pair<const MCSymbol *, const MCSymbol *>>
  getFrameBaseGaps() const {
    return FrameBaseGaps;
  }
  void addFrameBaseGap(const MCSymbol *Begin, const MCSymbol *End) {
    FrameBaseGaps.push_back({Begin, End});
  }
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_ALMMACHINEFUNCTIONINFO_H
