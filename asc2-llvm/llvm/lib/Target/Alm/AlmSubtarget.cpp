//===-- AlmSubtarget.cpp - Alm subtarget ------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The subtarget of Alm: the one set of parts that every function is compiled
// with.

#include "AlmSubtarget.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"

using namespace llvm;

#define DEBUG_TYPE "alm-subtarget"

#define GET_SUBTARGETINFO_TARGET_DESC
#define GET_SUBTARGETINFO_CTOR
#include "AlmGenSubtargetInfo.inc"

// Alm has one model, `generic`, and the features of Alm.td, as `long-calls`,
// come from FS.
AlmSubtarget::AlmSubtarget(const Triple &TT, StringRef CPU, StringRef FS,
                           const TargetMachine &TM)
    : AlmGenSubtargetInfo(TT, CPU, /*TuneCPU=*/CPU, FS), InstrInfo(*this),
      FrameLowering(*this), TLInfo(TM, *this),
      TSInfo(std::make_unique<AlmSelectionDAGInfo>()) {
  StringRef Model = CPU.empty() ? "generic" : CPU;
  ParseSubtargetFeatures(Model, /*TuneCPU=*/Model, FS);
}

AlmSubtarget::~AlmSubtarget() = default;
