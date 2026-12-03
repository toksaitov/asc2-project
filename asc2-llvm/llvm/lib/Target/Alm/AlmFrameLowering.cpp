//===-- AlmFrameLowering.cpp - Alm stack frames -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The prologue and the epilogue of a function of Alm, the slots of its
// stack frame, and the instructions that give the stack back after a call.
// The prologue and the epilogue are TinyCC's (asc2-tcc/Readme.md):
//
//     push lr             mov fp sp
//     push fp             pop fp
//     mov sp fp           pop lr
//     sub N sp            ret
//     [and -A sp]
//     [mov sp r7]
//
// N is the size of the locals, of the slots of the registers r4-r7 that the
// function changes and keeps for its caller, and of the spills, in 4-byte
// words. `and` aligns `sp` to A, the largest alignment of a local, when A is
// more than 4, and `mov` keeps the aligned `sp` in `r7` when the function
// also moves `sp` itself. The registers r4-r7 are stored between `and` and
// `mov`.
//
// With `-g` or `-funwind-tables`, the prologue and the epilogue also carry
// the call frame information that lets a debugger find the caller's frame
// at any instruction: the canonical frame address (CFA) is the `sp` the
// function was called with, `sp` + 0 at the first instruction. It is `sp`
// + 8 after the pushes and `fp` + 8 from `mov sp fp` to `mov fp sp`, and
// `lr`, `fp` and each saved register lie at a fixed offset below it. A
// frame of any size, an aligned frame and an object of variable size move
// only `sp`, so none of them needs a line of its own. `__builtin_longjmp`
// loads the `fp` of its target and keeps the function's own in a scratch
// register, from which its rules reach the CFA (AlmAsmPrinter::emitLongjmp).

#include "AlmFrameLowering.h"
#include "AlmInstrInfo.h"
#include "AlmMachineFunctionInfo.h"
#include "AlmSubtarget.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/CodeGen/RegisterScavenging.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

// The saved `lr` and `fp` lie between the arguments and the locals: the
// first local is 8 bytes below the `sp` that the function was called with.
static constexpr int SavedBytes = 8;

// The stack is aligned to 4 bytes at a call, as TinyCC keeps it. A local
// keeps the alignment of its type, and LLVM places it at a multiple of it
// from the `sp` that the function was called with. When a local needs more
// than 4, a `long long` or a `double`, the prologue rounds `sp` down to its
// alignment with `and`, and the locals are reached from `sp`, the arguments
// from `fp`. A function with a variable-sized object moves `sp` below them,
// so it keeps the aligned `sp` in `r7`, the base register, and reaches its
// locals from there (hasBP).
AlmFrameLowering::AlmFrameLowering(const AlmSubtarget &STI)
    : TargetFrameLowering(StackGrowsDown, /*StackAlignment=*/Align(4),
                          /*LocalAreaOffset=*/-SavedBytes,
                          /*TransientStackAlignment=*/Align(4),
                          /*StackRealignable=*/true) {}

// The base register `r7` holds the aligned `sp` of a function that both
// aligns its frame and moves `sp` for an object of variable size: the
// locals are below `fp` by a distance that depends on the alignment, and
// above `sp` by one that depends on the objects. The register is reserved
// in such a function (AlmRegisterInfo::getReservedRegs), and saved for the
// caller as the ABI asks.
bool AlmFrameLowering::hasBP(const MachineFunction &MF) const {
  return MF.getFrameInfo().hasVarSizedObjects() &&
         MF.getSubtarget().getRegisterInfo()->hasStackRealignment(MF);
}

void AlmFrameLowering::determineCalleeSaves(MachineFunction &MF,
                                            BitVector &SavedRegs,
                                            RegScavenger *RS) const {
  TargetFrameLowering::determineCalleeSaves(MF, SavedRegs, RS);
  if (!hasBP(MF))
    return;
  SavedRegs.set(Alm::R7);

  // Inline assembly that binds `r7` to an operand or clobbers it would move
  // the locals of such a function.
  for (const MachineBasicBlock &MBB : MF)
    for (const MachineInstr &MI : MBB) {
      if (!MI.isInlineAsm())
        continue;
      for (const MachineOperand &MO : MI.operands())
        if (MO.isReg() && MO.getReg() == Alm::R7) {
          MI.emitInlineAsmError("inline assembly uses r7, the base of the "
                                "locals in a function that aligns its frame "
                                "and has an object of variable size");
          break;
        }
    }
}

// `sp` changes by Amount, `sub` for a negative one: one instruction when
// Amount fits into 16 bits, and through `r3` when it does not. The prologue
// and the end of a call leave nothing in `r3`, and the flags are dead there.
static void adjustSP(MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
                     const DebugLoc &DL, const TargetInstrInfo &TII,
                     int64_t Amount, MachineInstr::MIFlag Flag) {
  if (Amount == 0)
    return;

  bool Sub = Amount < 0;
  uint64_t Bytes = Sub ? -(uint64_t)Amount : Amount;
  MachineInstr *MI;
  if (isInt<16>(Bytes)) {
    MI = BuildMI(MBB, I, DL, TII.get(Sub ? Alm::SUBri : Alm::ADDri), Alm::SP)
             .addReg(Alm::SP)
             .addImm(Bytes)
             .setMIFlag(Flag);
  } else {
    BuildMI(MBB, I, DL, TII.get(Alm::LI32), Alm::R3)
        .addImm(Bytes)
        .setMIFlag(Flag);
    MI = BuildMI(MBB, I, DL, TII.get(Sub ? Alm::SUBrr : Alm::ADDrr), Alm::SP)
             .addReg(Alm::SP)
             .addReg(Alm::R3, RegState::Kill)
             .setMIFlag(Flag);
  }
  MI->addRegisterDead(Alm::FLAGS,
                      MBB.getParent()->getSubtarget().getRegisterInfo());
}

// One line of call frame information, `.cfi_*`, before I.
static void emitCFI(MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
                    const DebugLoc &DL, const TargetInstrInfo &TII,
                    const MCCFIInstruction &Inst, MachineInstr::MIFlag Flag) {
  unsigned Index = MBB.getParent()->addFrameInst(Inst);
  BuildMI(MBB, I, DL, TII.get(TargetOpcode::CFI_INSTRUCTION))
      .addCFIIndex(Index)
      .setMIFlag(Flag);
}

// The number of a register in the call frame information.
static unsigned dwarfReg(const MachineFunction &MF, MCRegister Reg) {
  return MF.getContext().getRegisterInfo()->getDwarfRegNum(Reg, true);
}

void AlmFrameLowering::emitPrologue(MachineFunction &MF,
                                    MachineBasicBlock &MBB) const {
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  MachineBasicBlock::iterator I = MBB.begin();
  DebugLoc DL;
  bool CFI = MF.needsFrameMoves();
  MachineInstr::MIFlag Setup = MachineInstr::FrameSetup;

  BuildMI(MBB, I, DL, TII.get(Alm::PUSHr))
      .addReg(Alm::LR, RegState::Kill)
      .setMIFlag(MachineInstr::FrameSetup);
  if (CFI) {
    emitCFI(MBB, I, DL, TII, MCCFIInstruction::cfiDefCfaOffset(nullptr, 4),
            Setup);
    emitCFI(MBB, I, DL, TII,
            MCCFIInstruction::createOffset(nullptr, dwarfReg(MF, Alm::LR), -4),
            Setup);
  }
  BuildMI(MBB, I, DL, TII.get(Alm::PUSHr))
      .addReg(Alm::FP, RegState::Kill)
      .setMIFlag(MachineInstr::FrameSetup);
  if (CFI) {
    emitCFI(MBB, I, DL, TII, MCCFIInstruction::cfiDefCfaOffset(nullptr, 8),
            Setup);
    emitCFI(MBB, I, DL, TII,
            MCCFIInstruction::createOffset(nullptr, dwarfReg(MF, Alm::FP), -8),
            Setup);
  }
  BuildMI(MBB, I, DL, TII.get(Alm::MOV), Alm::FP)
      .addReg(Alm::SP)
      .setMIFlag(MachineInstr::FrameSetup);
  if (CFI)
    emitCFI(MBB, I, DL, TII,
            MCCFIInstruction::createDefCfaRegister(nullptr,
                                                   dwarfReg(MF, Alm::FP)),
            Setup);
  adjustSP(MBB, I, DL, TII, -(int64_t)MFI.getStackSize(),
           MachineInstr::FrameSetup);

  if (MF.getSubtarget().getRegisterInfo()->hasStackRealignment(MF)) {
    // A mask wider than the 16 bits of `and` goes through `r3`, as in
    // adjustSP.
    int64_t Mask = -(int64_t)MFI.getMaxAlign().value();
    MachineInstr *MI;
    if (isInt<16>(Mask)) {
      MI = BuildMI(MBB, I, DL, TII.get(Alm::ANDri), Alm::SP)
               .addReg(Alm::SP)
               .addImm(Mask)
               .setMIFlag(MachineInstr::FrameSetup);
    } else {
      BuildMI(MBB, I, DL, TII.get(Alm::LI32), Alm::R3)
          .addImm(Mask)
          .setMIFlag(MachineInstr::FrameSetup);
      MI = BuildMI(MBB, I, DL, TII.get(Alm::ANDrr), Alm::SP)
               .addReg(Alm::SP)
               .addReg(Alm::R3, RegState::Kill)
               .setMIFlag(MachineInstr::FrameSetup);
    }
    MI->addRegisterDead(Alm::FLAGS, MF.getSubtarget().getRegisterInfo());
  }

  // The stores of the saved registers follow the prologue. Their slots are
  // reached from `fp` (getFrameIndexReference), so each lies at its offset
  // from the CFA, and `r7` is set after its own store.
  while (I != MBB.end() && I->getOpcode() == Alm::SRm &&
         I->getOperand(1).isFI() &&
         MFI.isCalleeSavedObjectIndex(I->getOperand(1).getIndex()))
    ++I;
  if (CFI)
    for (const CalleeSavedInfo &CS : MFI.getCalleeSavedInfo())
      emitCFI(MBB, I, DL, TII,
              MCCFIInstruction::createOffset(
                  nullptr, dwarfReg(MF, CS.getReg()),
                  MFI.getObjectOffset(CS.getFrameIdx())),
              Setup);
  if (hasBP(MF)) {
    BuildMI(MBB, I, DL, TII.get(Alm::MOV), Alm::R7)
        .addReg(Alm::SP)
        .setMIFlag(MachineInstr::FrameSetup);
  }
}

void AlmFrameLowering::emitEpilogue(MachineFunction &MF,
                                    MachineBasicBlock &MBB) const {
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  MachineBasicBlock::iterator I = MBB.getFirstTerminator();
  DebugLoc DL = I != MBB.end() ? I->getDebugLoc() : DebugLoc();
  bool CFI = MF.needsFrameMoves();
  MachineInstr::MIFlag Destroy = MachineInstr::FrameDestroy;

  // The saved registers are loaded back before the epilogue.
  if (CFI)
    for (const CalleeSavedInfo &CS : MFI.getCalleeSavedInfo())
      emitCFI(MBB, I, DL, TII,
              MCCFIInstruction::createRestore(nullptr,
                                              dwarfReg(MF, CS.getReg())),
              Destroy);

  // `fp` is where `sp` was after the two pushes, whatever the function has
  // pushed or allocated since.
  BuildMI(MBB, I, DL, TII.get(Alm::MOV), Alm::SP)
      .addReg(Alm::FP)
      .setMIFlag(MachineInstr::FrameDestroy);
  if (CFI)
    emitCFI(MBB, I, DL, TII,
            MCCFIInstruction::cfiDefCfa(nullptr, dwarfReg(MF, Alm::SP), 8),
            Destroy);
  BuildMI(MBB, I, DL, TII.get(Alm::POP), Alm::FP)
      .setMIFlag(MachineInstr::FrameDestroy);
  if (CFI) {
    emitCFI(MBB, I, DL, TII, MCCFIInstruction::cfiDefCfaOffset(nullptr, 4),
            Destroy);
    emitCFI(MBB, I, DL, TII,
            MCCFIInstruction::createRestore(nullptr, dwarfReg(MF, Alm::FP)),
            Destroy);
  }
  BuildMI(MBB, I, DL, TII.get(Alm::POP), Alm::LR)
      .setMIFlag(MachineInstr::FrameDestroy);
  if (CFI) {
    emitCFI(MBB, I, DL, TII, MCCFIInstruction::cfiDefCfaOffset(nullptr, 0),
            Destroy);
    emitCFI(MBB, I, DL, TII,
            MCCFIInstruction::createRestore(nullptr, dwarfReg(MF, Alm::LR)),
            Destroy);
  }
}

// LLVM counts the offset of a slot from the `sp` that the function was
// called with, and `fp` is 8 bytes below it. In an aligned frame, a local is
// counted from the `sp` the function would have been called with to give
// the aligned `sp`: the frame and the 8 bytes above it, whose size LLVM
// makes a multiple of the alignment. It is reached from `sp`, or from `r7`
// where `sp` moves (hasBP). The saved registers and the
// scavenger's slots, which LLVM places first, stay reached from `fp`: the
// alignment only adds a gap below them, and a slot of the scavenger must
// be within a displacement of its register however large the frame is.
StackOffset AlmFrameLowering::getFrameIndexReference(const MachineFunction &MF,
                                                     int FI,
                                                     Register &FrameReg) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  const AlmMachineFunctionInfo *AFI = MF.getInfo<AlmMachineFunctionInfo>();

  if (!MFI.isFixedObjectIndex(FI) && !MFI.isCalleeSavedObjectIndex(FI) &&
      !AFI->isScavengingFrameIndex(FI) &&
      MF.getSubtarget().getRegisterInfo()->hasStackRealignment(MF)) {
    FrameReg = hasBP(MF) ? Alm::R7 : Alm::SP;
    return StackOffset::getFixed(MFI.getObjectOffset(FI) +
                                 MFI.getStackSize() + SavedBytes);
  }
  FrameReg = Alm::FP;
  return StackOffset::getFixed(MFI.getObjectOffset(FI) + SavedBytes);
}

// The frame base of the debug information, from which DW_OP_fbreg reaches
// what getFrameIndexReference reaches from `fp`: the CFA less the saved
// `lr` and `fp`, which is `fp` from `mov sp fp` to `mov fp sp`. It is taken
// through the call frame information, so it stays this function's where
// `fp` is not: before `mov sp fp`, after `pop fp`, and in
// `__builtin_longjmp` from its load of the target's `fp`, where the CFA is
// reached from a copy of this one (AlmAsmPrinter::emitLongjmp). With -g
// every function has the call frame information this needs.
TargetFrameLowering::DwarfFrameBase
AlmFrameLowering::getDwarfFrameBase(const MachineFunction &MF) const {
  DwarfFrameBase FrameBase;
  FrameBase.Kind = DwarfFrameBase::CFA;
  FrameBase.Location.Offset = -SavedBytes;
  return FrameBase;
}

// The jump of each `__builtin_longjmp`, where the frame lies below the
// target's `sp`, free for the next push or interrupt. The frame base is a
// location list that ends at the jump, so a debugger finds no variable of
// the frame there.
void AlmFrameLowering::getDwarfFrameBaseGaps(
    const MachineFunction &MF,
    SmallVectorImpl<std::pair<const MCSymbol *, const MCSymbol *>> &Gaps)
    const {
  append_range(Gaps, MF.getInfo<AlmMachineFunctionInfo>()->getFrameBaseGaps());
}

// The arguments of a call are stored at `sp` and above it. The place for
// them is part of the frame, as large as the largest call needs, so `sp`
// does not move at a call. A function with a variable-sized object moves
// `sp` itself, so there `sub` takes the place before each call and `add`
// gives it back after it.
bool AlmFrameLowering::hasReservedCallFrame(const MachineFunction &MF) const {
  return !MF.getFrameInfo().hasVarSizedObjects();
}

MachineBasicBlock::iterator AlmFrameLowering::eliminateCallFramePseudoInstr(
    MachineFunction &MF, MachineBasicBlock &MBB,
    MachineBasicBlock::iterator I) const {
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();

  if (!hasReservedCallFrame(MF)) {
    // `r3` may hold an argument at a call, so `adjustSP` cannot take it
    // for a large Amount; `sp` moves in steps that one `sub` or `add`
    // takes instead.
    int64_t Amount = alignTo(TII.getFrameSize(*I), getStackAlign());
    int64_t Sign = I->getOpcode() == TII.getCallFrameSetupOpcode() ? -1 : 1;
    while (Amount > 0) {
      int64_t Step = std::min<int64_t>(Amount, 32764);
      adjustSP(MBB, I, I->getDebugLoc(), TII, Sign * Step,
               MachineInstr::NoFlags);
      Amount -= Step;
    }
  }
  return MBB.erase(I);
}

// Whether operand N of MI is the slot of an address that a displacement
// follows: the first part of an operand `mem` of an Alm instruction, or of
// an operand `m` of inline assembly (AlmDAGToDAGISel::
// SelectInlineAsmMemoryOperand). A frame index of another instruction, as
// the last operand of LOCAL_ESCAPE, becomes a number and takes no register
// (AlmRegisterInfo::eliminateFrameIndex).
static bool isFrameAddress(const MachineInstr &MI, unsigned N) {
  if (!MI.getOperand(N).isFI())
    return false;
  if (MI.isInlineAsm()) {
    int Flag = MI.findInlineAsmFlagIdx(N);
    return Flag >= 0 && N == unsigned(Flag) + 1 &&
           InlineAsm::Flag(MI.getOperand(Flag).getImm()).isMemKind();
  }
  const MCInstrDesc &Desc = MI.getDesc();
  return N < Desc.getNumOperands() &&
         Desc.operands()[N].OperandType == MCOI::OPERAND_MEMORY;
}

// The most addresses that one instruction may reach beyond a displacement.
// An operand that repeats the slot and the displacement of another shares
// its register (AlmRegisterInfo::eliminateFrameIndex) and is counted once.
// The places of the locals are not known yet; they lie no farther than
// Locals from the register they are counted from. The arguments lie above
// `fp` at the places that the caller gave them, and a structure passed by
// value lies among them whole, so an argument after a structure of 32 KB,
// or a field near its end, is far even in a small frame. LEA forms any
// address without a register (AlmInstrInfo::expandPostRAPseudo) and is not
// counted.
static unsigned countFarAddresses(const MachineFunction &MF, int64_t Locals) {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  unsigned Most = 0;
  for (const MachineBasicBlock &MBB : MF)
    for (const MachineInstr &MI : MBB) {
      if (MI.isDebugInstr() || MI.getOpcode() == Alm::LEA)
        continue;
      SmallVector<std::pair<int, int64_t>, 4> Far;
      for (unsigned N = 0; N < MI.getNumOperands(); ++N) {
        if (!isFrameAddress(MI, N))
          continue;
        int FI = MI.getOperand(N).getIndex();
        int64_t Disp = MI.getOperand(N + 1).getImm();
        int64_t Reach = MFI.isFixedObjectIndex(FI)
                            ? MFI.getObjectOffset(FI) + SavedBytes + Disp
                            : Locals + std::abs(Disp);
        if (!isInt<16>(Reach) && !is_contained(Far, std::make_pair(FI, Disp)))
          Far.push_back({FI, Disp});
      }
      Most = std::max<unsigned>(Most, Far.size());
    }
  return Most;
}

// A slot farther than a 16-bit displacement reaches is reached through a
// register that the scavenger finds; when none is free, it keeps one in a
// slot of its own, which LLVM places next to the saved registers, close to
// `fp`, in every frame. A load or a store reaches one address, but inline
// assembly has a frame index for each of its memory operands that names a
// slot, and the registers of the far ones are live at once, so the frame
// has a slot of the scavenger for each address that one instruction may
// reach far. Each such slot moves the locals 4 bytes farther from `fp`, so
// the addresses are counted again until the slots cover them.
void AlmFrameLowering::processFunctionBeforeFrameFinalized(
    MachineFunction &MF, RegScavenger *RS) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  AlmMachineFunctionInfo *AFI = MF.getInfo<AlmMachineFunctionInfo>();

  if (!RS)
    return;

  int64_t Locals = MFI.estimateStackSize(MF) + SavedBytes;
  unsigned Slots = 0;
  for (unsigned Far; (Far = countFarAddresses(MF, Locals + 4 * Slots)) > Slots;)
    Slots = Far;
  for (unsigned I = 0; I < Slots; ++I) {
    int FI = MFI.CreateSpillStackObject(4, Align(4));
    RS->addScavengingFrameIndex(FI);
    AFI->addScavengingFrameIndex(FI);
  }
}

// In a frame larger than a displacement reaches, the small slots, as the
// spills and the scalar locals are, go next to `fp`, and the arrays below
// them, so that most of the slots are reached in one instruction. A smaller
// frame keeps LLVM's order, and so does every frame at -O0, where LLVM does
// not call this.
void AlmFrameLowering::orderFrameObjects(
    const MachineFunction &MF, SmallVectorImpl<int> &ObjectsToAllocate) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();

  if (isInt<16>(MFI.estimateStackSize(MF) + SavedBytes))
    return;

  llvm::stable_sort(ObjectsToAllocate, [&MFI](int A, int B) {
    return MFI.getObjectSize(A) < MFI.getObjectSize(B);
  });
}
