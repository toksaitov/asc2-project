//===-- Alm.cpp - Alm TargetInfo of clang -----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The macros that the compiler defines for Alm, and the names of its
// registers in C.

#include "Alm.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/MacroBuilder.h"
#include "clang/Basic/TargetBuiltins.h"

using namespace clang;
using namespace clang::targets;

// The builtins of BuiltinsAlm.def, in the tables that clang looks a name up
// in.
static constexpr int NumBuiltins = Alm::LastTSBuiltin - Builtin::FirstTSBuiltin;

static constexpr llvm::StringTable BuiltinStrings =
    CLANG_BUILTIN_STR_TABLE_START
#define BUILTIN CLANG_BUILTIN_STR_TABLE
#include "clang/Basic/BuiltinsAlm.def"
    ;

static constexpr auto BuiltinInfos = Builtin::MakeInfos<NumBuiltins>({
#define BUILTIN CLANG_BUILTIN_ENTRY
#include "clang/Basic/BuiltinsAlm.def"
});

llvm::SmallVector<Builtin::InfosShard>
AlmTargetInfo::getTargetBuiltins() const {
  return {{&BuiltinStrings, BuiltinInfos}};
}

// The registers that C code may name. The order is free: LLVM finds a
// register by its name.
const char *const AlmTargetInfo::GCCRegNames[] = {
    "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "fp", "sp", "lr"};

ArrayRef<const char *> AlmTargetInfo::getGCCRegNames() const {
  return llvm::ArrayRef(GCCRegNames);
}

// `__alm__` names the instruction set. `__asc2__` names the computer, and it
// is the macro that TinyCC defines for the same machine, so a source file
// that tests it compiles with both.
void AlmTargetInfo::getTargetDefines(const LangOptions &Opts,
                                     MacroBuilder &Builder) const {
  Builder.defineMacro("__alm__");
  Builder.defineMacro("__asc2__");
}
