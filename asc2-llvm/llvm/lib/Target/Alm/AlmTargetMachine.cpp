//===-- AlmTargetMachine.cpp - Alm code generator ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The code generator for Alm, its registration and its pipeline of passes.
// Programs are linked statically at fixed addresses, so the code is not
// position-independent unless it is asked for.
//
// The pipeline is LLVM's, with Alm's instruction selector, and with branch
// relaxation last: a jump inside a function reaches 128 KB each way, and
// one that does not reach becomes a jump through a register
// (AlmInstrInfo.cpp). Before it, the calls of a function too long for the
// thunks of the linker become calls through a register (AlmLongCalls.cpp).

#include "AlmTargetMachine.h"
#include "Alm.h"
#include "AlmMachineFunctionInfo.h"
#include "AlmTargetTransformInfo.h"
#include "TargetInfo/AlmTargetInfo.h"
#include "llvm/CodeGen/Passes.h"
#include "llvm/CodeGen/TargetLoweringObjectFileImpl.h"
#include "llvm/CodeGen/TargetPassConfig.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/PassRegistry.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;

extern "C" LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAlmTarget() {
  RegisterTargetMachine<AlmTargetMachine> X(getTheAlmTarget());
  PassRegistry &PR = *PassRegistry::getPassRegistry();
  initializeAlmAsmPrinterPass(PR);
  initializeAlmDAGToDAGISelLegacyPass(PR);
  initializeAlmLongCallsPass(PR);
}

AlmTargetMachine::AlmTargetMachine(const Target &T, const Triple &TT,
                                   StringRef CPU, StringRef FS,
                                   const TargetOptions &Options,
                                   std::optional<Reloc::Model> RM,
                                   std::optional<CodeModel::Model> CM,
                                   CodeGenOptLevel OL, bool JIT)
    : CodeGenTargetMachineImpl(T, TT.computeDataLayout(), TT, CPU, FS, Options,
                               RM.value_or(Reloc::Static),
                               getEffectiveCodeModel(CM, CodeModel::Small), OL),
      TLOF(std::make_unique<TargetLoweringObjectFileELF>()),
      Subtarget(TT, CPU, FS, *this) {
  initAsmInfo();

  // A block laid out after an epilogue, such as the target of a computed
  // goto, runs with the frame still set up. The pass gives it back the
  // prologue's rules with .cfi_remember_state and .cfi_restore_state.
  setCFIFixup(true);
}

AlmTargetMachine::~AlmTargetMachine() = default;

TargetTransformInfo
AlmTargetMachine::getTargetTransformInfo(const Function &F) const {
  return TargetTransformInfo(std::make_unique<AlmTTIImpl>(this, F));
}

MachineFunctionInfo *AlmTargetMachine::createMachineFunctionInfo(
    BumpPtrAllocator &Allocator, const Function &F,
    const TargetSubtargetInfo *STI) const {
  return AlmMachineFunctionInfo::create<AlmMachineFunctionInfo>(Allocator, F,
                                                                STI);
}

namespace {

class AlmPassConfig : public TargetPassConfig {
public:
  AlmPassConfig(AlmTargetMachine &TM, PassManagerBase &PM)
      : TargetPassConfig(TM, PM) {}

  AlmTargetMachine &getAlmTargetMachine() const {
    return getTM<AlmTargetMachine>();
  }

  void addIRPasses() override;
  bool addInstSelector() override;
  void addPreEmitPass() override;
};

} // end anonymous namespace

TargetPassConfig *AlmTargetMachine::createPassConfig(PassManagerBase &PM) {
  return new AlmPassConfig(*this, PM);
}

// AtomicExpand turns the atomic operations into calls of `__atomic_*`; see
// AlmTargetLowering.
void AlmPassConfig::addIRPasses() {
  addPass(createAtomicExpandLegacyPass());
  TargetPassConfig::addIRPasses();
}

bool AlmPassConfig::addInstSelector() {
  addPass(createAlmISelDag(getAlmTargetMachine(), getOptLevel()));
  return false;
}

void AlmPassConfig::addPreEmitPass() {
  addPass(createAlmLongCalls());
  addPass(&BranchRelaxationPassID);
}
