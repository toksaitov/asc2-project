//===------ Alm.cpp - Emit LLVM Code for Alm builtins ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The builtins of BuiltinsAlm.def as calls of the intrinsics of
// IntrinsicsAlm.td, which the code generator selects one instruction each.
//
//===----------------------------------------------------------------------===//

#include "CGBuiltin.h"
#include "clang/Basic/TargetBuiltins.h"
#include "llvm/IR/IntrinsicsAlm.h"

using namespace clang;
using namespace CodeGen;
using namespace llvm;

Value *CodeGenFunction::EmitAlmBuiltinExpr(unsigned BuiltinID,
                                           const CallExpr *E) {
  switch (BuiltinID) {
  default:
    return nullptr;
  case Alm::BI__builtin_alm_dot4: {
    Value *Acc = EmitScalarExpr(E->getArg(0));
    Value *A = EmitScalarExpr(E->getArg(1));
    Value *B = EmitScalarExpr(E->getArg(2));
    return Builder.CreateCall(CGM.getIntrinsic(Intrinsic::alm_dot4),
                              {Acc, A, B});
  }
  case Alm::BI__builtin_alm_ssat:
    return Builder.CreateCall(CGM.getIntrinsic(Intrinsic::alm_ssat),
                              EmitScalarExpr(E->getArg(0)));
  case Alm::BI__builtin_alm_usat:
    return Builder.CreateCall(CGM.getIntrinsic(Intrinsic::alm_usat),
                              EmitScalarExpr(E->getArg(0)));
  // `popcnt` is the generic count of the bits, which the optimizer knows.
  case Alm::BI__builtin_alm_popcnt:
    return Builder.CreateCall(CGM.getIntrinsic(Intrinsic::ctpop, Int32Ty),
                              EmitScalarExpr(E->getArg(0)));

  // The register of the array is a constant, which Sema has checked, and
  // stays one in IR: the instruction names it in its encoding.
  case Alm::BI__builtin_alm_array_set: {
    llvm::APSInt Reg = E->getArg(0)->EvaluateKnownConstInt(getContext());
    Value *V = EmitScalarExpr(E->getArg(1));
    return Builder.CreateCall(CGM.getIntrinsic(Intrinsic::alm_array_set),
                              {ConstantInt::get(Int32Ty, Reg.getSExtValue()), V});
  }
  case Alm::BI__builtin_alm_array_get: {
    llvm::APSInt Reg = E->getArg(0)->EvaluateKnownConstInt(getContext());
    return Builder.CreateCall(CGM.getIntrinsic(Intrinsic::alm_array_get),
                              ConstantInt::get(Int32Ty, Reg.getSExtValue()));
  }
  case Alm::BI__builtin_alm_dotv:
    return Builder.CreateCall(CGM.getIntrinsic(Intrinsic::alm_dotv),
                              EmitScalarExpr(E->getArg(0)));
  case Alm::BI__builtin_alm_learn:
    return Builder.CreateCall(CGM.getIntrinsic(Intrinsic::alm_learn),
                              EmitScalarExpr(E->getArg(0)));
  case Alm::BI__builtin_alm_xsh:
    return Builder.CreateCall(CGM.getIntrinsic(Intrinsic::alm_xsh),
                              EmitScalarExpr(E->getArg(0)));

  // `dotm` adds the sum of row I to Acc[I] and stores it in Out[I], for the
  // three rows of the array. The intrinsic takes and gives the three words.
  case Alm::BI__builtin_alm_dotm: {
    Address Acc = EmitPointerWithAlignment(E->getArg(0));
    Address Out = EmitPointerWithAlignment(E->getArg(1));
    Value *In[3];
    for (unsigned I = 0; I < 3; ++I)
      In[I] = Builder.CreateLoad(Builder.CreateConstInBoundsGEP(Acc, I));
    Value *Sums = Builder.CreateCall(CGM.getIntrinsic(Intrinsic::alm_dotm), In);
    Value *Last = nullptr;
    for (unsigned I = 0; I < 3; ++I)
      Last = Builder.CreateStore(Builder.CreateExtractValue(Sums, I),
                                 Builder.CreateConstInBoundsGEP(Out, I));
    return Last;
  }
  }
}
