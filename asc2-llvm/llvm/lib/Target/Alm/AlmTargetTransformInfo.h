//===-- AlmTargetTransformInfo.h - Alm cost model ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// What the operations of Alm cost, for the optimizer. LLVM's model built from
// the tables of the code generator answers, except that Alm has no vector
// registers: the vectorizers then leave the code as it is, instead of making
// vectors that the code generator would have to take apart again.

#ifndef LLVM_LIB_TARGET_ALM_ALMTARGETTRANSFORMINFO_H
#define LLVM_LIB_TARGET_ALM_ALMTARGETTRANSFORMINFO_H

#include "AlmTargetMachine.h"
#include "llvm/Analysis/TargetTransformInfo.h"
#include "llvm/CodeGen/BasicTTIImpl.h"
#include "llvm/Support/ErrorHandling.h"

namespace llvm {

class AlmTTIImpl final : public BasicTTIImplBase<AlmTTIImpl> {
  using BaseT = BasicTTIImplBase<AlmTTIImpl>;
  friend BaseT;

  const AlmSubtarget *ST;
  const AlmTargetLowering *TLI;

  const AlmSubtarget *getST() const { return ST; }
  const AlmTargetLowering *getTLI() const { return TLI; }

public:
  explicit AlmTTIImpl(const AlmTargetMachine *TM, const Function &F)
      : BaseT(TM, F.getDataLayout()), ST(TM->getSubtargetImpl(F)),
        TLI(ST->getTargetLowering()) {}

  // r0-r7 hold the values of a function. The class 1 is the vector
  // registers of LLVM's vectorizers, which Alm does not have.
  unsigned getNumberOfRegisters(unsigned ClassID) const override {
    return ClassID == 1 ? 0 : 8;
  }

  TypeSize
  getRegisterBitWidth(TargetTransformInfo::RegisterKind K) const override {
    switch (K) {
    case TargetTransformInfo::RGK_Scalar:
      return TypeSize::getFixed(32);
    case TargetTransformInfo::RGK_FixedWidthVector:
      return TypeSize::getFixed(0);
    case TargetTransformInfo::RGK_ScalableVector:
      return TypeSize::getScalable(0);
    }
    llvm_unreachable("unknown kind of register");
  }
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_ALMTARGETTRANSFORMINFO_H
