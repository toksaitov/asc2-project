//===-- Alm.cpp - Alm ABI of clang ------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// How clang passes and returns the values of C for Alm. The rules are the
// calling convention of TinyCC for the same machine, so the functions of the
// two compilers call each other:
//
// * Every argument is on the stack and takes a whole number of 4-byte words,
//   whatever the alignment of its type.
// * A `char` or a `short` is passed and returned as an `int`.
// * A structure is copied onto the stack in place of an argument. An empty
//   structure of C takes no word.
// * A function that returns a structure gets the address of a place for it
//   as a hidden first argument.
//
// The places themselves, the stack words and the registers `r0` and `r1` of
// a result, are the code generator's: `AlmCallingConv.td` in LLVM.

#include "ABIInfoImpl.h"
#include "TargetInfo.h"

using namespace clang;
using namespace clang::CodeGen;

namespace {

class AlmABIInfo : public DefaultABIInfo {
  // The size of a word of the stack in bytes
  static const unsigned SlotSize = 4;

public:
  AlmABIInfo(CodeGen::CodeGenTypes &CGT) : DefaultABIInfo(CGT) {}

  void computeInfo(CGFunctionInfo &FI) const override;
  ABIArgInfo classifyArgumentType(QualType Ty) const;
  RValue EmitVAArg(CodeGenFunction &CGF, Address VAListAddr, QualType Ty,
                   AggValueSlot Slot) const override;
};

} // end anonymous namespace

// A result follows the rules that clang has for every target: a number is
// returned as it is, a small one extended to 32 bits, and a structure goes
// to the place that the hidden argument names.
void AlmABIInfo::computeInfo(CGFunctionInfo &FI) const {
  if (!getCXXABI().classifyReturnType(FI))
    FI.getReturnInfo() = classifyReturnType(FI.getReturnType());
  for (auto &Arg : FI.arguments())
    Arg.info = classifyArgumentType(Arg.type);
}

// A structure is passed as a copy on the stack: `byval` in LLVM. The copy
// lies at a 4-byte boundary. A function whose structure needs 8 copies it
// once more into a place of its own.
//
// An empty structure of C has 0 bytes and takes no word of the stack, as in
// TinyCC and in gcc for i386, so that `va_arg` of it, which moves the pointer
// by 0 bytes, leaves the pointer at the next argument. An empty class of C++
// has 1 byte and takes a word.
ABIArgInfo AlmABIInfo::classifyArgumentType(QualType Ty) const {
  Ty = useFirstFieldIfTransparentUnion(Ty);

  if (!isAggregateTypeForABI(Ty) ||
      getRecordArgABI(Ty, getCXXABI()) == CGCXXABI::RAA_Indirect)
    return DefaultABIInfo::classifyArgumentType(Ty);

  if (isEmptyRecord(getContext(), Ty, /*AllowArrays=*/true) &&
      getContext().getTypeSize(Ty) == 0)
    return ABIArgInfo::getIgnore();

  CharUnits Align = getContext().getTypeAlignInChars(Ty);
  CharUnits Slot = CharUnits::fromQuantity(SlotSize);
  return ABIArgInfo::getIndirect(Slot, getDataLayout().getAllocaAddrSpace(),
                                 /*ByVal=*/true, /*Realign=*/Align > Slot);
}

// `va_arg` reads the next words of the stack and moves the pointer past
// them. A 64-bit number is read where it was pushed, at a 4-byte boundary.
RValue AlmABIInfo::EmitVAArg(CodeGenFunction &CGF, Address VAListAddr,
                             QualType Ty, AggValueSlot Slot) const {
  return emitVoidPtrVAArg(CGF, VAListAddr, Ty, /*IsIndirect=*/false,
                          getContext().getTypeInfoInChars(Ty),
                          CharUnits::fromQuantity(SlotSize),
                          /*AllowHigherAlign=*/false, Slot);
}

namespace {

class AlmTargetCodeGenInfo : public TargetCodeGenInfo {
public:
  AlmTargetCodeGenInfo(CodeGen::CodeGenTypes &CGT)
      : TargetCodeGenInfo(std::make_unique<AlmABIInfo>(CGT)) {}
};

} // end anonymous namespace

std::unique_ptr<TargetCodeGenInfo>
CodeGen::createAlmTargetCodeGenInfo(CodeGenModule &CGM) {
  return std::make_unique<AlmTargetCodeGenInfo>(CGM.getTypes());
}
