//===-- Alm.h - Alm TargetInfo of clang -------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The C types and the macros of Alm, the instruction set of the Almurut II
// SoC. The sizes are those of TinyCC for the same machine, so the object
// files of the two compilers agree: `int`, `long` and a pointer are 32 bits,
// `long long` is 64 bits and aligned to 8 bytes, `char` has a sign. The data
// layout is the one LLVM has for the triple.

#ifndef LLVM_CLANG_LIB_BASIC_TARGETS_ALM_H
#define LLVM_CLANG_LIB_BASIC_TARGETS_ALM_H

#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/TargetOptions.h"
#include "llvm/Support/Compiler.h"
#include "llvm/TargetParser/Triple.h"

namespace clang {
namespace targets {

class LLVM_LIBRARY_VISIBILITY AlmTargetInfo : public TargetInfo {
  static const char *const GCCRegNames[];

public:
  AlmTargetInfo(const llvm::Triple &Triple, const TargetOptions &)
      : TargetInfo(Triple) {
    // `TargetInfo` starts with the sizes of a 32-bit machine. The types that
    // the headers give a name differ from its choice: `size_t` is
    // `unsigned int` and not `unsigned long`, as in TinyCC and in the Linux
    // kernel on a 32-bit machine.
    SizeType = UnsignedInt;
    PtrDiffType = SignedInt;
    IntPtrType = SignedInt;

    // The machine has no instruction for a floating-point number. `float`
    // and `double` keep the formats of IEEE 754 that `TargetInfo` starts
    // with, `long double` is a `double`, and the code generator calls the
    // runtime library for every operation on them.

    // The machine has no register that points at the variables of a thread.
    TLSSupported = false;

    // The stack is aligned to 4 bytes, and a frame is realigned only for a
    // local of a larger alignment, so `alloca` and `__attribute__((aligned))`
    // with no argument promise 4 bytes and no more. A larger promise lets
    // the optimizer drop a check of the low bits of an address that the
    // stack does not keep.
    SuitableAlign = 32;
    DefaultAlignForAttributeAligned = 32;

    resetDataLayout();
  }

  void getTargetDefines(const LangOptions &Opts,
                        MacroBuilder &Builder) const override;

  // The builtins of BuiltinsAlm.def.
  llvm::SmallVector<Builtin::InfosShard> getTargetBuiltins() const override;

  // `va_list` is a pointer to the next argument on the stack.
  BuiltinVaListKind getBuiltinVaListKind() const override {
    return TargetInfo::VoidPtrBuiltinVaList;
  }

  // `__builtin_setjmp` and `__builtin_longjmp`, which the code generator
  // lowers (AlmISelLowering.cpp).
  bool hasSjLjLowering() const override { return true; }

  // The names that `register int x asm("r4")` and the list of changed
  // registers of an `asm` statement accept.
  ArrayRef<const char *> getGCCRegNames() const override;

  ArrayRef<TargetInfo::GCCRegAlias> getGCCRegAliases() const override {
    return {};
  }

  // The constraints `r`, `i`, `n`, `m` and `g` of an `asm` statement are the
  // same for every target, and clang checks them before it asks here. Alm
  // has no constraint of its own.
  bool validateAsmConstraint(const char *&Name,
                             TargetInfo::ConstraintInfo &Info) const override {
    return false;
  }

  // An `asm` statement changes no register that it does not name.
  std::string_view getClobbers() const override { return ""; }
};

} // namespace targets
} // namespace clang

#endif // LLVM_CLANG_LIB_BASIC_TARGETS_ALM_H
