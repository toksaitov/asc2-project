//===-- AlmMCTargetDesc.h - Alm assembler parts -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The declarations of the assembler's parts and the names of the registers and
// instructions.

#ifndef LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMMCTARGETDESC_H
#define LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMMCTARGETDESC_H

#include <cstdint>
#include <memory>

namespace llvm {

class MCAsmBackend;
class MCCodeEmitter;
class MCContext;
class MCInstrInfo;
class MCObjectTargetWriter;
class MCRegisterInfo;
class MCSubtargetInfo;
class MCTargetOptions;
class Target;

// The encoder, in AlmMCCodeEmitter.cpp.
MCCodeEmitter *createAlmMCCodeEmitter(const MCInstrInfo &MCII, MCContext &Ctx);

// The fixups, in AlmAsmBackend.cpp.
MCAsmBackend *createAlmAsmBackend(const Target &T, const MCSubtargetInfo &STI,
                                  const MCRegisterInfo &MRI,
                                  const MCTargetOptions &Options);

// The relocations of ELF, in AlmELFObjectWriter.cpp.
std::unique_ptr<MCObjectTargetWriter> createAlmELFObjectWriter(uint8_t OSABI);

} // end namespace llvm

// The names of the registers, as `Alm::R0`.
#define GET_REGINFO_ENUM
#include "AlmGenRegisterInfo.inc"

// The names of the instructions, as `Alm::ADDrr`.
#define GET_INSTRINFO_ENUM
#define GET_INSTRINFO_MC_HELPER_DECLS
#include "AlmGenInstrInfo.inc"

#define GET_SUBTARGETINFO_ENUM
#include "AlmGenSubtargetInfo.inc"

#endif // LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMMCTARGETDESC_H
