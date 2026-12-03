//===-- AlmMCAsmInfo.h - Alm assembly syntax --------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The class of the assembly syntax: what the tools need to read and to write a
// line of assembly in the syntax of `asa`.

#ifndef LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMMCASMINFO_H
#define LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMMCASMINFO_H

#include "llvm/MC/MCAsmInfoELF.h"

namespace llvm {

class MCRegisterInfo;
class Triple;

class AlmMCAsmInfo : public MCAsmInfoELF {
public:
  AlmMCAsmInfo(const MCRegisterInfo &MRI, const Triple &TT,
               const MCTargetOptions &Options);

  bool isValidUnquotedName(StringRef Name) const override;
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_ALM_MCTARGETDESC_ALMMCASMINFO_H
