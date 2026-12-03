//===-- AlmAsmBackend.cpp - Alm fixups --------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The fixups: how the value of a label goes into an instruction or a word of
// data, and when it is left to the linker as a relocation.
//
// The choices are those of `asa`, so that both give the same object file: a
// jump or a call to a label in its own section, global or not, is resolved
// here and needs no relocation when it reaches the label; every other label is
// a relocation against the label itself, with the addend in the relocation and
// zeros in the field.

#include "MCTargetDesc/AlmAsmBackend.h"
#include "MCTargetDesc/AlmFixupKinds.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbolELF.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

// The opcodes of `jmp label` and `call label` (the `CPU_MNEM_` constants of
// asc.h, with `CPU_OPC_IMM` for the immediate form).
static constexpr uint8_t OPC_JMP_REL = 0xb0;
static constexpr uint8_t OPC_CALL_REL = 0xb1;

std::unique_ptr<MCObjectTargetWriter>
AlmAsmBackend::createObjectTargetWriter() const {
  return createAlmELFObjectWriter(MCELFObjectTargetWriter::getOSABI(OSType));
}

// The three fields of an instruction are its upper 16 bits.
MCFixupKindInfo AlmAsmBackend::getFixupKindInfo(MCFixupKind Kind) const {
  static const MCFixupKindInfo Infos[Alm::NumTargetFixupKinds] = {
      // name             offset bits flags
      {"fixup_alm_lo16", 16, 16, 0},
      {"fixup_alm_hi16", 16, 16, 0},
      {"fixup_alm_rel16", 16, 16, 0},
  };

  if (Kind < FirstTargetFixupKind)
    return MCAsmBackend::getFixupKindInfo(Kind);

  assert(unsigned(Kind - FirstTargetFixupKind) < Alm::NumTargetFixupKinds &&
         "A fixup kind of Alm");
  return Infos[Kind - FirstTargetFixupKind];
}

// A jump or a call to a label in the same section is resolved here, as `asa`
// resolves it, also when the label is global: Alm has no shared libraries
// that could take the label's place. A weak label may be replaced by the
// linker, so it is left to a relocation. A label more than 128 KB away is
// left to a relocation only where the linker may put a thunk, which changes
// `r3`: a `call`, and a `jmp` to the start of a symbol of type function,
// which is a tail call. Any other jump that far, to a global label too, is
// reported by `applyFixup`, since `r3` may hold a value there. Every other
// fixup is LLVM's default.
std::optional<bool> AlmAsmBackend::evaluateFixup(const MCFragment &F,
                                                 MCFixup &Fixup,
                                                 MCValue &Target,
                                                 uint64_t &Value) {
  if (Fixup.getKind() != Alm::fixup_alm_rel16)
    return std::nullopt;

  const MCSymbol *Add = Target.getAddSym();
  if (!Add || Target.getSubSym() || !Add->isInSection() ||
      &Add->getSection() != F.getParent())
    return std::nullopt;

  const auto *Sym = static_cast<const MCSymbolELF *>(Add);
  if (Sym->getBinding() == ELF::STB_WEAK)
    return std::nullopt;

  Value = Asm->getSymbolOffset(*Add) + Target.getConstant() -
          (Asm->getFragmentOffset(F) + Fixup.getOffset());
  if (isInt<16>((int64_t)Value / 4))
    return true;

  uint8_t Opcode = F.getContents()[Fixup.getOffset()];
  bool TailCall = Opcode == OPC_JMP_REL && Target.getConstant() == 0 &&
                  Sym->getType() == ELF::STT_FUNC;
  return Opcode != OPC_CALL_REL && !TailCall;
}

void AlmAsmBackend::applyFixup(const MCFragment &F, const MCFixup &Fixup,
                               const MCValue &Target, uint8_t *Data,
                               uint64_t Value, bool IsResolved) {
  unsigned Kind = Fixup.getKind();

  // A label in data is a 32-bit word: Alm has no relocation for a narrower
  // field or for a distance in data.
  if (!IsResolved && (Kind == FK_Data_1 || Kind == FK_Data_2 ||
                      (Kind == FK_Data_4 && Fixup.isPCRel()))) {
    getContext().reportError(Fixup.getLoc(),
                             "Alm has no relocation for this value: a label "
                             "in data is the address in a 32-bit word");
    return;
  }

  // For a relocation, the writer keeps the addend in the relocation and sets
  // the value to zero.
  maybeAddReloc(F, Fixup, Target, Value, IsResolved);

  unsigned Field = 0;
  switch (Kind) {
  case FK_Data_1:
  case FK_Data_2:
  case FK_Data_4: {
    unsigned Size = Kind == FK_Data_1 ? 1 : Kind == FK_Data_2 ? 2 : 4;
    for (unsigned I = 0; I != Size; ++I)
      Data[I] |= uint8_t(Value >> (8 * I));
    return;
  }
  case Alm::fixup_alm_lo16:
    Field = Value & 0xffff;
    break;
  case Alm::fixup_alm_hi16:
    Field = (Value >> 16) & 0xffff;
    break;
  case Alm::fixup_alm_rel16: {
    // The CPU counts the distance of a jump in instructions from the jump
    // itself.
    int64_t Distance = (int64_t)Value;
    if (Distance % 4 != 0) {
      getContext().reportError(Fixup.getLoc(),
                               "the target of the jump is not at a multiple "
                               "of 4 bytes from it");
      return;
    }
    if (!isInt<16>(Distance / 4)) {
      getContext().reportError(Fixup.getLoc(),
                               "the target is too far for the jump (load its "
                               "address into a register with 'li' and jump "
                               "through the register)");
      return;
    }
    Field = (Distance / 4) & 0xffff;
    break;
  }
  default:
    getContext().reportError(Fixup.getLoc(), "a fixup that Alm does not have");
    return;
  }

  // The field is the upper half of the instruction word, whose low byte is
  // first.
  Data[2] |= uint8_t(Field);
  Data[3] |= uint8_t(Field >> 8);
}

// Padding in code is `nop` words, so that a program may run through it, as
// through the padding of `.balign` before a loop; a zero word is `hlt`. Bytes
// short of a word are zeros, but no instruction starts there. Padding in data
// is zeros, which LLVM writes without this function.
bool AlmAsmBackend::writeNopData(raw_ostream &OS, uint64_t Count,
                                 const MCSubtargetInfo *STI) const {
  OS.write_zeros(Count % 4);
  for (uint64_t I = 0; I != Count / 4; ++I)
    OS.write("\x01\x00\x00\x00", 4);
  return true;
}

// An instruction must start at a multiple of 4 bytes in its section, as the
// CPU fetches words and `asa` requires it.
bool AlmAsmBackend::finishLayout() const {
  for (const Instruction &I : Instructions)
    if ((Asm->getFragmentOffset(*I.Fragment) + I.Offset) % 4 != 0)
      getContext().reportError(I.Loc, "an instruction must start at a "
                                      "multiple of 4 bytes in its section "
                                      "(use '.balign 4')");
  return false;
}

MCAsmBackend *llvm::createAlmAsmBackend(const Target &T,
                                        const MCSubtargetInfo &STI,
                                        const MCRegisterInfo &MRI,
                                        const MCTargetOptions &Options) {
  return new AlmAsmBackend(STI.getTargetTriple().getOS());
}
