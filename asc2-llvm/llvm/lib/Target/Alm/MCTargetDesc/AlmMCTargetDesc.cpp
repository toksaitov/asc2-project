//===-- AlmMCTargetDesc.cpp - Alm assembler parts ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The registration of the assembler's parts.

#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "MCTargetDesc/AlmInstPrinter.h"
#include "MCTargetDesc/AlmMCAsmInfo.h"
#include "TargetInfo/AlmTargetInfo.h"
#include "llvm/MC/MCInstrAnalysis.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;

// The tables that TableGen writes from Alm.td.
#define GET_INSTRINFO_MC_DESC
#define ENABLE_INSTR_PREDICATE_VERIFIER
#include "AlmGenInstrInfo.inc"

#define GET_SUBTARGETINFO_MC_DESC
#include "AlmGenSubtargetInfo.inc"

#define GET_REGINFO_MC_DESC
#include "AlmGenRegisterInfo.inc"

static MCInstrInfo *createAlmMCInstrInfo() {
  MCInstrInfo *X = new MCInstrInfo();
  InitAlmMCInstrInfo(X);
  return X;
}

// A call leaves its return address in `lr`.
static MCRegisterInfo *createAlmMCRegisterInfo(const Triple &TT) {
  MCRegisterInfo *X = new MCRegisterInfo();
  InitAlmMCRegisterInfo(X, Alm::LR);
  return X;
}

static MCAsmInfo *createAlmMCAsmInfo(const MCRegisterInfo &MRI,
                                     const Triple &TT,
                                     const MCTargetOptions &Options) {
  return new AlmMCAsmInfo(MRI, TT, Options);
}

static MCSubtargetInfo *createAlmMCSubtargetInfo(const Triple &TT,
                                                 StringRef CPU, StringRef FS) {
  return createAlmMCSubtargetInfoImpl(TT, CPU, /*TuneCPU=*/CPU, FS);
}

static MCInstPrinter *createAlmMCInstPrinter(const Triple &T,
                                             unsigned SyntaxVariant,
                                             const MCAsmInfo &MAI,
                                             const MCInstrInfo &MII,
                                             const MCRegisterInfo &MRI) {
  return new AlmInstPrinter(MAI, MII, MRI);
}

namespace {

// What `llvm-objdump` asks of an instruction: the target of a jump or a call,
// so that it prints the label there, as `call 0x2c <helper>`.
class AlmMCInstrAnalysis : public MCInstrAnalysis {
public:
  explicit AlmMCInstrAnalysis(const MCInstrInfo *Info)
      : MCInstrAnalysis(Info) {}

  bool evaluateBranch(const MCInst &Inst, uint64_t Addr, uint64_t Size,
                      uint64_t &Target) const override {
    const MCInstrDesc &Desc = Info->get(Inst.getOpcode());
    if (Desc.getNumOperands() == 0 ||
        Desc.operands()[0].OperandType != MCOI::OPERAND_PCREL ||
        !Inst.getOperand(0).isImm())
      return false;

    Target = (Addr + Inst.getOperand(0).getImm()) & 0xffffffff;
    return true;
  }
};

} // end anonymous namespace

static MCInstrAnalysis *createAlmMCInstrAnalysis(const MCInstrInfo *Info) {
  return new AlmMCInstrAnalysis(Info);
}

// The tools call this function at their start.
extern "C" LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAlmTargetMC() {
  Target &T = getTheAlmTarget();

  TargetRegistry::RegisterMCAsmInfo(T, createAlmMCAsmInfo);
  TargetRegistry::RegisterMCInstrInfo(T, createAlmMCInstrInfo);
  TargetRegistry::RegisterMCRegInfo(T, createAlmMCRegisterInfo);
  TargetRegistry::RegisterMCSubtargetInfo(T, createAlmMCSubtargetInfo);
  TargetRegistry::RegisterMCInstPrinter(T, createAlmMCInstPrinter);
  TargetRegistry::RegisterMCCodeEmitter(T, createAlmMCCodeEmitter);
  TargetRegistry::RegisterMCAsmBackend(T, createAlmAsmBackend);
  TargetRegistry::RegisterMCInstrAnalysis(T, createAlmMCInstrAnalysis);
}
