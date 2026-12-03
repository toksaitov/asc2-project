//===-- AlmAsmPrinter.cpp - Alm assembly printer ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The pass that prints the functions of a module as the assembly of `asa`, or
// gives their instructions to the object writer. It writes the instructions
// of `__builtin_setjmp` and `__builtin_longjmp`, and prints the operands of
// inline assembly: a register by its name, a number, a symbol, and memory as
// `disp(base)`.

#include "Alm.h"
#include "AlmFrameLowering.h"
#include "AlmMCInstLower.h"
#include "AlmMachineFunctionInfo.h"
#include "AlmSubtarget.h"
#include "AlmTargetMachine.h"
#include "MCTargetDesc/AlmInstPrinter.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "TargetInfo/AlmTargetInfo.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstBuilder.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

#define DEBUG_TYPE "asm-printer"

namespace {

class AlmAsmPrinter : public AsmPrinter {
public:
  static char ID;

  AlmAsmPrinter(TargetMachine &TM, std::unique_ptr<MCStreamer> Streamer)
      : AsmPrinter(TM, std::move(Streamer), ID) {}

  StringRef getPassName() const override { return "Alm Assembly Printer"; }

  bool doInitialization(Module &M) override;

  void emitInstruction(const MachineInstr *MI) override;
  void emitInst(const MCInst &Inst);
  void emitLongLoad(const MCInst &Inst);
  void emitSetjmp(const MachineInstr &MI);
  void emitLongjmp(const MachineInstr &MI);

  bool PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                       const char *ExtraCode, raw_ostream &OS) override;
  bool PrintAsmMemoryOperand(const MachineInstr *MI, unsigned OpNo,
                             const char *ExtraCode, raw_ostream &OS) override;
};

} // end anonymous namespace

// LLVM sends the call frame information of a function with an unwind table,
// `-funwind-tables`, to `.eh_frame`, and says nothing, which the assembler
// reads as `.cfi_sections .eh_frame`. Alm puts it in `.debug_frame` always,
// as AlmMCAsmInfo.cpp says, so the module says so at its start. With `-g`
// alone LLVM writes the same directive itself.
bool AlmAsmPrinter::doInitialization(Module &M) {
  bool Result = AsmPrinter::doInitialization(M);
  if (getModuleCFISectionType() == CFISection::EH)
    OutStreamer->emitCFISections(/*EH=*/false, /*Debug=*/true,
                                 /*SFrame=*/false);
  return Result;
}

void AlmAsmPrinter::emitInstruction(const MachineInstr *MI) {
  if (MI->getOpcode() == Alm::EH_SJLJ_SETJMP) {
    emitSetjmp(*MI);
    return;
  }
  if (MI->getOpcode() == Alm::EH_SJLJ_LONGJMP) {
    emitLongjmp(*MI);
    return;
  }

  AlmMCInstLower Lower(OutContext, *this);
  MCInst Inst;
  Lower.lower(MI, Inst);
  emitInst(Inst);
}

// One instruction, or two for `li` with 32 bits in an object file.
void AlmAsmPrinter::emitInst(const MCInst &Inst) {
  if (Inst.getOpcode() == Alm::LI32 && !OutStreamer->hasRawTextSupport())
    emitLongLoad(Inst);
  else
    EmitToStreamer(*OutStreamer, Inst);
}

// `li` with 32 bits is printed as one line, `li sym r0`, which the assembler
// writes as two instructions. Into an object file the printer writes the two
// itself, as the assembler does: `li` with the lower half, whose sign the CPU
// extends, and `lih` with the upper half. With a symbol, the two halves are
// the fixups of `R_ALM_LO16` and `R_ALM_HI16`.
void AlmAsmPrinter::emitLongLoad(const MCInst &Inst) {
  MCRegister Reg = Inst.getOperand(0).getReg();
  const MCOperand &Op = Inst.getOperand(1);

  MCInst Low, High;
  if (Op.isExpr()) {
    Low = MCInstBuilder(Alm::LI).addReg(Reg).addExpr(Op.getExpr());
    High =
        MCInstBuilder(Alm::LIH).addReg(Reg).addReg(Reg).addExpr(Op.getExpr());
  } else {
    uint32_t Value = Op.getImm();
    Low = MCInstBuilder(Alm::LI).addReg(Reg).addImm((int16_t)Value);
    High = MCInstBuilder(Alm::LIH).addReg(Reg).addReg(Reg).addImm(Value >> 16);
  }
  EmitToStreamer(*OutStreamer, Low);
  EmitToStreamer(*OutStreamer, High);
}

// `__builtin_setjmp(buf)`, EH_SJLJ_SETJMP. The code before it has stored
// `fp` in buf[0] and `sp` in buf[2] (AlmISelLowering.cpp). It stores the
// address of .Lresume in buf[1] and gives 0 in `r0`. `__builtin_longjmp`
// comes back to .Lresume with `fp` and `sp`, and there the setjmp gives 1:
//
//         li   .Lresume rS     rS is r0, or r1 when rB, the buffer, is r0
//         sr   rS 4(rB)
//         li   0 r0
//         jmp  .Ldone
//     .Lresume:
//         li   -N r7           in a function with a base register, r7 as
//         add  fp r7           the prologue leaves it: (fp - N) & -A, with
//         li   -A r0           N the size of the frame and A its alignment
//         and  r0 r7           (AlmFrameLowering.cpp)
//         li   1 r0
//     .Ldone:
void AlmAsmPrinter::emitSetjmp(const MachineInstr &MI) {
  const MachineFunction &MF = *MI.getMF();
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  MCRegister Buf = MI.getOperand(0).getReg();
  MCRegister Scratch = Buf == Alm::R0 ? Alm::R1 : Alm::R0;
  MCSymbol *Resume = OutContext.createTempSymbol();
  MCSymbol *Done = OutContext.createTempSymbol();

  emitInst(MCInstBuilder(Alm::LI32).addReg(Scratch).addExpr(
      MCSymbolRefExpr::create(Resume, OutContext)));
  emitInst(MCInstBuilder(Alm::SRm).addReg(Scratch).addReg(Buf).addImm(4));
  emitInst(MCInstBuilder(Alm::LI).addReg(Alm::R0).addImm(0));
  emitInst(MCInstBuilder(Alm::JMPi).addExpr(
      MCSymbolRefExpr::create(Done, OutContext)));

  OutStreamer->emitLabel(Resume);
  if (MF.getSubtarget<AlmSubtarget>().getFrameLowering()->hasBP(MF)) {
    emitInst(MCInstBuilder(Alm::LI32).addReg(Alm::R7).addImm(
        -(int64_t)MFI.getStackSize()));
    emitInst(MCInstBuilder(Alm::ADDrr)
                 .addReg(Alm::R7)
                 .addReg(Alm::R7)
                 .addReg(Alm::FP));
    emitInst(MCInstBuilder(Alm::LI32).addReg(Alm::R0).addImm(
        -(int64_t)MFI.getMaxAlign().value()));
    emitInst(MCInstBuilder(Alm::ANDrr)
                 .addReg(Alm::R7)
                 .addReg(Alm::R7)
                 .addReg(Alm::R0));
  }
  emitInst(MCInstBuilder(Alm::LI).addReg(Alm::R0).addImm(1));
  OutStreamer->emitLabel(Done);
}

// `__builtin_longjmp(buf, 1)`, EH_SJLJ_LONGJMP: `fp`, the address of
// .Lresume and `sp` from the buffer, and the jump (emitSetjmp).
//
//         mov  fp rF           rF is r1, or r2 when rB or rT is r1
//         .cfi_remember_state
//         .cfi_def_cfa rF, 8
//         lr   0(rB) fp
//         lr   4(rB) rT        rT is r0, or r1 when rB is r0
//         lr   8(rB) sp
//         .cfi_undefined lr    and fp and each register the function saved
// .Ltmp0:
//         jmp  rT
// .Ltmp1:                      when code of the function follows
//         .cfi_restore_state
//
// The buffer may lie in the frame of the function that jumps, below the
// `sp` of the buffer, where an interrupt pushes its words once `sp` has
// that value. `sp` is loaded last, after every word of the buffer is read.
//
// The rest of the function finds its CFA at `fp` + 8 (AlmFrameLowering.cpp),
// but here `fp` is the target's after the first load. `rF` keeps this
// function's `fp`, and the CFA is reached from it until the jump; so are
// the variables of the frame, whose debug information reaches them from
// the CFA (AlmFrameLowering::getDwarfFrameBase). Once `sp` is the
// target's, this frame's words lie below it, free for the next push or
// interrupt: its caller's registers are lost, and a debugger unwinds no
// further. The frame base ends at .Ltmp0 and, when code follows, begins
// again at .Ltmp1 (AlmFrameLowering::getDwarfFrameBaseGaps), so no
// variable of the frame is found at the jump. The registers are a caller's
// to change, and the instructions are the same with and without the call
// frame information and the debug information.
void AlmAsmPrinter::emitLongjmp(const MachineInstr &MI) {
  const MCRegisterInfo &MRI = *OutContext.getRegisterInfo();
  MCRegister Buf = MI.getOperand(0).getReg();
  MCRegister Target = Buf == Alm::R0 ? Alm::R1 : Alm::R0;
  MCRegister Frame = Buf == Alm::R1 || Target == Alm::R1 ? Alm::R2 : Alm::R1;
  assert(Buf != Alm::FP && Buf != Alm::SP && "The buffer is in r0-r7");
  bool CFI = MF->needsFrameMoves() &&
             getFunctionCFISectionType(*MF) != CFISection::None;

  emitInst(MCInstBuilder(Alm::MOV).addReg(Frame).addReg(Alm::FP));
  if (CFI) {
    emitCFIInstruction(MCCFIInstruction::createRememberState(nullptr));
    emitCFIInstruction(MCCFIInstruction::cfiDefCfa(
        nullptr, MRI.getDwarfRegNum(Frame, true), 8));
  }
  emitInst(MCInstBuilder(Alm::LRm).addReg(Alm::FP).addReg(Buf).addImm(0));
  emitInst(MCInstBuilder(Alm::LRm).addReg(Target).addReg(Buf).addImm(4));
  emitInst(MCInstBuilder(Alm::LRm).addReg(Alm::SP).addReg(Buf).addImm(8));
  if (CFI) {
    for (MCRegister Reg : {Alm::LR, Alm::FP})
      emitCFIInstruction(MCCFIInstruction::createUndefined(
          nullptr, MRI.getDwarfRegNum(Reg, true)));
    for (const CalleeSavedInfo &CS : MF->getFrameInfo().getCalleeSavedInfo())
      emitCFIInstruction(MCCFIInstruction::createUndefined(
          nullptr, MRI.getDwarfRegNum(CS.getReg(), true)));
  }
  bool Last = &MF->back() == MI.getParent();
  bool Debug = MF->getFunction().getSubprogram();
  MCSymbol *Released = Debug ? OutContext.createTempSymbol() : nullptr;
  MCSymbol *Resumed = Debug && !Last ? OutContext.createTempSymbol() : nullptr;
  if (Released) {
    OutStreamer->emitLabel(Released);
    MF->getInfo<AlmMachineFunctionInfo>()->addFrameBaseGap(Released, Resumed);
  }
  emitInst(MCInstBuilder(Alm::JMPr).addReg(Target));
  if (Resumed)
    OutStreamer->emitLabel(Resumed);
  // A rule after the function's last instruction would lie outside its
  // range, as AsmPrinter::emitCFIInstruction says.
  if (CFI && !Last)
    emitCFIInstruction(MCCFIInstruction::createRestoreState(nullptr));
}

// An operand of `asm("..." : : "r"(x), "i"(4))`. The letters after `%` that
// every target has, as `%c0` for a number without its syntax, are LLVM's.
bool AlmAsmPrinter::PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                                    const char *ExtraCode, raw_ostream &OS) {
  if (ExtraCode && ExtraCode[0])
    return AsmPrinter::PrintAsmOperand(MI, OpNo, ExtraCode, OS);

  const MachineOperand &MO = MI->getOperand(OpNo);
  switch (MO.getType()) {
  case MachineOperand::MO_Register:
    OS << AlmInstPrinter::getRegisterName(MO.getReg());
    return false;
  case MachineOperand::MO_Immediate:
    OS << MO.getImm();
    return false;
  case MachineOperand::MO_GlobalAddress:
  case MachineOperand::MO_ExternalSymbol:
  case MachineOperand::MO_BlockAddress:
    PrintSymbolOperand(MO, OS);
    return false;
  case MachineOperand::MO_MachineBasicBlock:
    MO.getMBB()->getSymbol()->print(OS, MAI);
    return false;
  default:
    return true;
  }
}

// A memory operand of the constraint `m`: a register and a displacement,
// printed as `asa` writes memory, `8(fp)`.
bool AlmAsmPrinter::PrintAsmMemoryOperand(const MachineInstr *MI,
                                          unsigned OpNo,
                                          const char *ExtraCode,
                                          raw_ostream &OS) {
  if (ExtraCode && ExtraCode[0])
    return true;

  const MachineOperand &Base = MI->getOperand(OpNo);
  if (!Base.isReg())
    return true;

  // The word before the operands of the constraint says how many there are:
  // the register and the displacement, or the register alone.
  int64_t Disp = 0;
  const InlineAsm::Flag Flags(MI->getOperand(OpNo - 1).getImm());
  if (Flags.getNumOperandRegisters() == 2) {
    const MachineOperand &DispMO = MI->getOperand(OpNo + 1);
    if (!DispMO.isImm())
      return true;
    Disp = DispMO.getImm();
  }
  OS << Disp << '(' << AlmInstPrinter::getRegisterName(Base.getReg()) << ')';
  return false;
}

char AlmAsmPrinter::ID = 0;

INITIALIZE_PASS(AlmAsmPrinter, "alm-asm-printer", "Alm Assembly Printer",
                false, false)

// The tools call this function at their start.
extern "C" LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAlmAsmPrinter() {
  RegisterAsmPrinter<AlmAsmPrinter> X(getTheAlmTarget());
}
