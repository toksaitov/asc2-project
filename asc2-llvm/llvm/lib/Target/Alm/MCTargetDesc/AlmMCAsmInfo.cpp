//===-- AlmMCAsmInfo.cpp - Alm assembly syntax ------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The assembly syntax: the comment character, the directives and the names
// of symbols.

#include "MCTargetDesc/AlmMCAsmInfo.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/MC/MCRegisterInfo.h"

using namespace llvm;

// What LLVM takes when nothing is set is the syntax of `asa`: a comment from
// `#` to the end of the line, `.byte`, `.short` and `.long` for data, `.align`
// in bytes, and the low byte first. LLVM's lexer also takes `/* */` and `//`
// comments, which a `.S` file needs, since the C preprocessor reads `#` as
// the start of a directive there.
//
// C has no exceptions here, so the call frame information is for a debugger
// only and goes to `.debug_frame`, with `-g` and with `-funwind-tables`
// alike: see `doInitialization` in AlmAsmPrinter.cpp. `.eh_frame` would need
// a 32-bit relocation relative to the place, which Alm does not have; the
// addresses of `.debug_frame` are absolute, `R_ALM_32`. At the first
// instruction of a function the frame starts at `sp`, and `lr` holds the
// return address: the number of `lr` is given in AlmMCTargetDesc.cpp. The
// CIE states both, the rule of `lr` as `DW_CFA_same_value`, so that a
// debugger needs no default of its own for the return address, at the entry
// or after the epilogue's `.cfi_restore lr`.
//
// With `-g` the rest of the debugging information, `.debug_info`,
// `.debug_line` and the tables they name, is written too; without
// SupportsDebugInformation the printer of the code writes none of it.
AlmMCAsmInfo::AlmMCAsmInfo(const MCRegisterInfo &MRI, const Triple &TT,
                           const MCTargetOptions &Options)
    : MCAsmInfoELF(Options) {
  SupportsDebugInformation = true;
  UsesCFIWithoutEH = true;

  unsigned SP = MRI.getDwarfRegNum(Alm::SP, /*isEH=*/true);
  unsigned LR = MRI.getDwarfRegNum(Alm::LR, /*isEH=*/true);
  addInitialFrameState(MCCFIInstruction::cfiDefCfa(nullptr, SP, 0));
  addInitialFrameState(MCCFIInstruction::createSameValue(nullptr, LR));
}

// The name of a register, as `r0` or `fp`, is a register wherever an operand
// goes, so a symbol of that name, a global of C among them, is written in
// quotes: `call "fp"`.
static bool isRegisterName(StringRef Name) {
  if (StringSwitch<bool>(Name)
          .Cases({"fp", "sp", "lr", "ip", "flags"}, true)
          .Default(false))
    return true;

  // `r0` to `r7`, `cr0` to `cr8`, and `w0` to `w2` and `x0` to `x2` of the
  // array.
  unsigned Number;
  if (Name.consume_front("cr"))
    return Name.size() == 1 && !Name.getAsInteger(10, Number) && Number <= 8;
  if (Name.consume_front("r"))
    return Name.size() == 1 && !Name.getAsInteger(10, Number) && Number <= 7;
  if (Name.consume_front("w") || Name.consume_front("x"))
    return Name.size() == 1 && !Name.getAsInteger(10, Number) && Number <= 2;
  return false;
}

bool AlmMCAsmInfo::isValidUnquotedName(StringRef Name) const {
  return !isRegisterName(Name) && MCAsmInfo::isValidUnquotedName(Name);
}
