//===-- AlmDisassembler.cpp - Alm disassembler ------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The disassembler, which decodes four bytes into an instruction for
// `llvm-objdump -d`. TableGen writes the tables that find the instruction by
// its opcode and the fields of its operands; the functions here turn a field
// into an operand.

#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "TargetInfo/AlmTargetInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDecoder.h"
#include "llvm/MC/MCDecoderOps.h"
#include "llvm/MC/MCDisassembler/MCDisassembler.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;
using namespace llvm::MCD;

#define DEBUG_TYPE "alm-disassembler"

typedef MCDisassembler::DecodeStatus DecodeStatus;

namespace {

class AlmDisassembler : public MCDisassembler {
public:
  AlmDisassembler(const MCSubtargetInfo &STI, MCContext &Ctx)
      : MCDisassembler(STI, Ctx) {}

  DecodeStatus getInstruction(MCInst &Instr, uint64_t &Size,
                              ArrayRef<uint8_t> Bytes, uint64_t Address,
                              raw_ostream &CStream) const override;
};

} // end anonymous namespace

// The thirteen registers of an instruction by their numbers: `ip` and `flags`
// may stand wherever a register of GPR does, as in the assembler.
static const MCPhysReg CPURegs[] = {
    Alm::R0, Alm::R1, Alm::R2, Alm::R3, Alm::R4,  Alm::R5,   Alm::R6,
    Alm::R7, Alm::FP, Alm::SP, Alm::LR, Alm::IP,  Alm::FLAGS};

static DecodeStatus DecodeGPRRegisterClass(MCInst &Inst, uint64_t Number,
                                           uint64_t Address,
                                           const MCDisassembler *Decoder) {
  if (Number >= std::size(CPURegs))
    return MCDisassembler::Fail;

  Inst.addOperand(MCOperand::createReg(CPURegs[Number]));
  return MCDisassembler::Success;
}

// The control registers, `cr0` to `cr8`.
static DecodeStatus DecodeCRRegisterClass(MCInst &Inst, uint64_t Number,
                                          uint64_t Address,
                                          const MCDisassembler *Decoder) {
  static const MCPhysReg Regs[] = {Alm::CR0, Alm::CR1, Alm::CR2,
                                   Alm::CR3, Alm::CR4, Alm::CR5,
                                   Alm::CR6, Alm::CR7, Alm::CR8};
  if (Number >= std::size(Regs))
    return MCDisassembler::Fail;

  Inst.addOperand(MCOperand::createReg(Regs[Number]));
  return MCDisassembler::Success;
}

// The registers of the array: `w0` to `w2` are 0 to 2 and `x0` to `x2` are 4
// to 6; 3 and 7 name no register.
static DecodeStatus DecodeARRegisterClass(MCInst &Inst, uint64_t Number,
                                          uint64_t Address,
                                          const MCDisassembler *Decoder) {
  static const MCPhysReg Regs[] = {Alm::W0, Alm::W1, Alm::W2, 0,
                                   Alm::X0, Alm::X1, Alm::X2, 0};
  if (Number >= std::size(Regs) || !Regs[Number])
    return MCDisassembler::Fail;

  Inst.addOperand(MCOperand::createReg(Regs[Number]));
  return MCDisassembler::Success;
}

// The CPU extends the sign of an immediate value from 16 bits.
static DecodeStatus decodeSImm16(MCInst &Inst, uint64_t Field,
                                 uint64_t Address,
                                 const MCDisassembler *Decoder) {
  Inst.addOperand(MCOperand::createImm(SignExtend64<16>(Field)));
  return MCDisassembler::Success;
}

// Memory is 20 bits: the number of the register above the displacement.
static DecodeStatus decodeMemOperand(MCInst &Inst, uint64_t Field,
                                     uint64_t Address,
                                     const MCDisassembler *Decoder) {
  if (DecodeGPRRegisterClass(Inst, Field >> 16, Address, Decoder) !=
      MCDisassembler::Success)
    return MCDisassembler::Fail;

  Inst.addOperand(MCOperand::createImm(SignExtend64<16>(Field & 0xffff)));
  return MCDisassembler::Success;
}

// The field of a jump is the distance in instructions, and the operand the
// distance in bytes, which the printer adds to the address of the jump.
static DecodeStatus decodeTarget(MCInst &Inst, uint64_t Field,
                                 uint64_t Address,
                                 const MCDisassembler *Decoder) {
  Inst.addOperand(MCOperand::createImm(SignExtend64<16>(Field) * 4));
  return MCDisassembler::Success;
}

#include "AlmGenDisassemblerTables.inc"

// The tables decode instructions of 32 bits.
namespace {
template <> constexpr uint32_t InsnBitWidth<uint32_t> = 32;
} // end anonymous namespace

// An instruction is one 32-bit word, its low byte first.
DecodeStatus AlmDisassembler::getInstruction(MCInst &Instr, uint64_t &Size,
                                             ArrayRef<uint8_t> Bytes,
                                             uint64_t Address,
                                             raw_ostream &CStream) const {
  if (Bytes.size() < 4) {
    Size = 0;
    return MCDisassembler::Fail;
  }

  uint32_t Word = support::endian::read32le(Bytes.data());
  Size = 4;
  DecodeStatus Result =
      decodeInstruction(DecoderTable32, Instr, Word, Address, this, STI);
  if (Result != MCDisassembler::Success)
    return Result;

  // Two words that the tables take and the CPU refuses, as `cpu_decode` of
  // `asc.h` does: `int` with a number above 255, and `dotm` with a register
  // whose rows would go past `r7`, since the array has 3 rows
  // (`CPU_DOT_ROWS`).
  unsigned RegB = (Word >> 8) & 0xf;
  if ((Instr.getOpcode() == Alm::INT && Instr.getOperand(0).getImm() > 0xff) ||
      (Instr.getOpcode() == Alm::DOTM && RegB + 3 - 1 > 7))
    return MCDisassembler::Fail;

  return MCDisassembler::Success;
}

static MCDisassembler *createAlmDisassembler(const Target &T,
                                             const MCSubtargetInfo &STI,
                                             MCContext &Ctx) {
  return new AlmDisassembler(STI, Ctx);
}

// The tools call this function at their start.
extern "C" LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAlmDisassembler() {
  TargetRegistry::RegisterMCDisassembler(getTheAlmTarget(),
                                         createAlmDisassembler);
}
