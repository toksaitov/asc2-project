//===-- Alm.h - What the Alm target shares ----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// What the files of the Alm target share: the passes that one file makes and
// another puts into the pipeline.

#ifndef LLVM_LIB_TARGET_ALM_ALM_H
#define LLVM_LIB_TARGET_ALM_ALM_H

#include "llvm/Support/CodeGen.h"

namespace llvm {

class AlmTargetMachine;
class FunctionPass;
class PassRegistry;

// The instruction selector, in AlmISelDAGToDAG.cpp.
FunctionPass *createAlmISelDag(AlmTargetMachine &TM, CodeGenOptLevel OptLevel);

// The long calls of a function too long for a thunk, in AlmLongCalls.cpp.
FunctionPass *createAlmLongCalls();

void initializeAlmAsmPrinterPass(PassRegistry &);
void initializeAlmDAGToDAGISelLegacyPass(PassRegistry &);
void initializeAlmLongCallsPass(PassRegistry &);

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_ALM_H
