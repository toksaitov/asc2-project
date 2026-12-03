//===-- AlmTargetInfo.cpp - Alm target registration -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Registers the target under the name `alm` for the triples whose
// architecture is `alm`.

#include "TargetInfo/AlmTargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/TargetParser/Triple.h"

using namespace llvm;

Target &llvm::getTheAlmTarget() {
  static Target TheAlmTarget;
  return TheAlmTarget;
}

extern "C" LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAlmTargetInfo() {
  RegisterTarget<Triple::alm> X(getTheAlmTarget(), "alm",
                                "Alm, the instruction set of Almurut II",
                                "Alm");
}
