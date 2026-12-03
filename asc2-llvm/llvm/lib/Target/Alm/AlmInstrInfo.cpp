//===-- AlmInstrInfo.cpp - Alm instruction information ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The moves between registers, the spills and reloads, and the branches of
// Alm for the passes after instruction selection: the optimizer of the
// control flow takes a branch apart and puts it together again, and branch
// relaxation makes a jump long when its target is too far.

#include "AlmInstrInfo.h"
#include "AlmSubtarget.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineMemOperand.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/RegisterScavenging.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Target/TargetMachine.h"

using namespace llvm;

#define GET_INSTRINFO_CTOR_DTOR
#include "AlmGenInstrInfo.inc"

// ADJCALLSTACKDOWN and ADJCALLSTACKUP begin and end a call
// (AlmPatterns.td).
AlmInstrInfo::AlmInstrInfo(const AlmSubtarget &STI)
    : AlmGenInstrInfo(STI, RI, Alm::ADJCALLSTACKDOWN, Alm::ADJCALLSTACKUP),
      RI() {}

void AlmInstrInfo::copyPhysReg(MachineBasicBlock &MBB,
                               MachineBasicBlock::iterator I,
                               const DebugLoc &DL, Register DestReg,
                               Register SrcReg, bool KillSrc,
                               bool RenamableDest, bool RenamableSrc) const {
  if (!Alm::GPRRegClass.contains(DestReg, SrcReg))
    report_fatal_error("a copy between registers that are not general");

  BuildMI(MBB, I, DL, get(Alm::MOV), DestReg)
      .addReg(SrcReg, getKillRegState(KillSrc));
}

// A spill slot is a word at `fp` plus its offset, which the frame index
// stands for until the frame is laid out.
static MachineMemOperand *getFrameMemOperand(MachineFunction &MF, int FI,
                                             MachineMemOperand::Flags Flags) {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  return MF.getMachineMemOperand(MachinePointerInfo::getFixedStack(MF, FI),
                                 Flags, MFI.getObjectSize(FI),
                                 MFI.getObjectAlign(FI));
}

void AlmInstrInfo::storeRegToStackSlot(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI, Register SrcReg,
    bool isKill, int FrameIndex, const TargetRegisterClass *RC, Register VReg,
    MachineInstr::MIFlag Flags) const {
  MachineFunction &MF = *MBB.getParent();
  DebugLoc DL = MI != MBB.end() ? MI->getDebugLoc() : DebugLoc();

  BuildMI(MBB, MI, DL, get(Alm::SRm))
      .addReg(SrcReg, getKillRegState(isKill))
      .addFrameIndex(FrameIndex)
      .addImm(0)
      .addMemOperand(
          getFrameMemOperand(MF, FrameIndex, MachineMemOperand::MOStore))
      .setMIFlag(Flags);
}

void AlmInstrInfo::loadRegFromStackSlot(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI, Register DestReg,
    int FrameIndex, const TargetRegisterClass *RC, Register VReg,
    unsigned SubReg, MachineInstr::MIFlag Flags) const {
  MachineFunction &MF = *MBB.getParent();
  DebugLoc DL = MI != MBB.end() ? MI->getDebugLoc() : DebugLoc();

  BuildMI(MBB, MI, DL, get(Alm::LRm), DestReg)
      .addFrameIndex(FrameIndex)
      .addImm(0)
      .addMemOperand(
          getFrameMemOperand(MF, FrameIndex, MachineMemOperand::MOLoad))
      .setMIFlag(Flags);
}

// `lr 0(slot) rB`, which the optimizers recognize as a reload.
Register AlmInstrInfo::isLoadFromStackSlot(const MachineInstr &MI,
                                           int &FrameIndex) const {
  if (MI.getOpcode() == Alm::LRm && MI.getOperand(1).isFI() &&
      MI.getOperand(2).isImm() && MI.getOperand(2).getImm() == 0) {
    FrameIndex = MI.getOperand(1).getIndex();
    return MI.getOperand(0).getReg();
  }
  return Register();
}

// `sr rA 0(slot)`, a spill.
Register AlmInstrInfo::isStoreToStackSlot(const MachineInstr &MI,
                                          int &FrameIndex) const {
  if (MI.getOpcode() == Alm::SRm && MI.getOperand(1).isFI() &&
      MI.getOperand(2).isImm() && MI.getOperand(2).getImm() == 0) {
    FrameIndex = MI.getOperand(1).getIndex();
    return MI.getOperand(0).getReg();
  }
  return Register();
}

// An instruction is 4 bytes and `li` with 32 bits is 8; inline assembly is
// counted by its lines. EH_SJLJ_SETJMP is 24 bytes more in a function with
// a base register, which it sets again (AlmAsmPrinter::emitSetjmp).
unsigned AlmInstrInfo::getInstSizeInBytes(const MachineInstr &MI) const {
  const MachineFunction &MF = *MI.getParent()->getParent();
  if (MI.isInlineAsm())
    return getInlineAsmLength(MI.getOperand(0).getSymbolName(),
                              MF.getTarget().getMCAsmInfo());
  if (MI.getOpcode() == Alm::EH_SJLJ_SETJMP &&
      MF.getSubtarget<AlmSubtarget>().getFrameLowering()->hasBP(MF))
    return MI.getDesc().getSize() + 24;
  return MI.getDesc().getSize();
}

// A shift of the selector reads the flags undef (AlmISelLowering.cpp): the
// read takes no value, so CSE, hoisting and sinking may move or merge the
// shift as if it did not read them.
bool AlmInstrInfo::isIgnorableUse(const MachineOperand &MO) const {
  return MO.getReg() == Alm::FLAGS && MO.isUndef();
}

// The registers of the array by the number of their encoding, which
// ARRAY_SET and ARRAY_GET take as an immediate operand. Number 3 is no
// register.
static const unsigned ArrayRegs[] = {Alm::W0, Alm::W1, Alm::W2,
                                     Alm::NoRegister,
                                     Alm::X0, Alm::X1, Alm::X2};

static unsigned getArrayReg(int64_t Number) {
  if (Number < 0 || Number > 6 || Number == 3)
    report_fatal_error("an invalid register of the array");
  return ArrayRegs[Number];
}

// ARRAY_SET and ARRAY_GET become `mov` to and from the register of the
// array that their immediate operand names, and DOTM3 becomes `dotm r0`,
// which also adds to `r1` and `r2`.
//
// LEA, the address of a place in memory, a register and a displacement:
// after the frame is laid out the register is `fp`. It becomes
//
//     mov fp rB                li  -40000 rB
//     add -16 rB         or    lih -40000 rB
//                              add fp rB
//
// for a displacement that does not fit into 16 bits. CMPJNE, the end of the
// loop that copies a structure (AlmPatterns.td), becomes `cmp 0 rN` and
// `jne`.
bool AlmInstrInfo::expandPostRAPseudo(MachineInstr &MI) const {
  MachineBasicBlock &MBB = *MI.getParent();
  DebugLoc DL = MI.getDebugLoc();

  switch (MI.getOpcode()) {
  case Alm::ARRAY_SET:
    BuildMI(MBB, MI, DL, get(Alm::MTA), getArrayReg(MI.getOperand(0).getImm()))
        .add(MI.getOperand(1));
    MBB.erase(MI);
    return true;
  case Alm::ARRAY_GET:
    BuildMI(MBB, MI, DL, get(Alm::MFA), MI.getOperand(0).getReg())
        .addReg(getArrayReg(MI.getOperand(1).getImm()));
    MBB.erase(MI);
    return true;
  case Alm::DOTM3:
    BuildMI(MBB, MI, DL, get(Alm::DOTM), Alm::R0)
        .addReg(Alm::R0)
        .addReg(Alm::R1, RegState::ImplicitDefine)
        .addReg(Alm::R2, RegState::ImplicitDefine)
        .addReg(Alm::R1, RegState::Implicit)
        .addReg(Alm::R2, RegState::Implicit);
    MBB.erase(MI);
    return true;
  case Alm::CMPJNE:
    BuildMI(MBB, MI, DL, get(Alm::CMPri))
        .addImm(0)
        .addReg(MI.getOperand(0).getReg(),
                getKillRegState(MI.getOperand(0).isKill()));
    BuildMI(MBB, MI, DL, get(Alm::JNEi)).addMBB(MI.getOperand(1).getMBB());
    MBB.erase(MI);
    return true;
  case Alm::LEA:
    break;
  default:
    return false;
  }

  Register Dest = MI.getOperand(0).getReg();
  Register Base = MI.getOperand(1).getReg();
  int64_t Disp = MI.getOperand(2).getImm();
  bool FlagsDead = MI.registerDefIsDead(Alm::FLAGS, &RI);

  MachineInstr *Add = nullptr;
  if (isInt<16>(Disp)) {
    if (Dest != Base)
      BuildMI(MBB, MI, DL, get(Alm::MOV), Dest).addReg(Base);
    if (Disp != 0)
      Add = BuildMI(MBB, MI, DL, get(Alm::ADDri), Dest)
                .addReg(Dest)
                .addImm(Disp);
  } else {
    if (Dest == Base)
      report_fatal_error("an address of more than 16 bits of displacement "
                         "from its own register");
    BuildMI(MBB, MI, DL, get(Alm::LI32), Dest).addImm(Disp);
    Add = BuildMI(MBB, MI, DL, get(Alm::ADDrr), Dest)
              .addReg(Dest)
              .addReg(Base);
  }
  if (Add && FlagsDead)
    Add->addRegisterDead(Alm::FLAGS, &RI);
  MBB.erase(MI);
  return true;
}

// The conditional jumps with a target in the immediate form, by the number
// of their condition in `cpu_cond_code` (AlmInstrInfo.td, Cond).
static const unsigned CondJumps[] = {
    Alm::JEi, Alm::JNEi, Alm::JLi,  Alm::JGEi, Alm::JLEi,
    Alm::JGi, Alm::JBi,  Alm::JAEi, Alm::JBEi, Alm::JAi,
};

static int getCondOfJump(unsigned Opcode) {
  for (unsigned C = 0; C < std::size(CondJumps); ++C)
    if (CondJumps[C] == Opcode)
      return C;
  return -1;
}

// The opposite of each condition: equal and not equal, less and greater or
// equal, and so on. They come in pairs, so the opposite of C is C ^ 1.
static unsigned getOppositeCond(unsigned C) { return C ^ 1; }

// A block ends in nothing, in `jmp`, in a conditional jump, or in a
// conditional jump followed by `jmp`. The condition is one immediate operand,
// the number of the condition.
bool AlmInstrInfo::analyzeBranch(MachineBasicBlock &MBB,
                                 MachineBasicBlock *&TBB,
                                 MachineBasicBlock *&FBB,
                                 SmallVectorImpl<MachineOperand> &Cond,
                                 bool AllowModify) const {
  // The terminators of the block, the last first.
  SmallVector<MachineInstr *, 2> Terms;
  for (MachineInstr &MI : llvm::reverse(MBB)) {
    if (MI.isDebugInstr())
      continue;
    if (!isUnpredicatedTerminator(MI))
      break;
    if (Terms.size() == 2)
      return true;
    Terms.push_back(&MI);
  }

  if (Terms.empty())
    return false;

  MachineInstr *Last = Terms[0];
  int LastCond = getCondOfJump(Last->getOpcode());

  if (Terms.size() == 1) {
    if (Last->getOpcode() == Alm::JMPi) {
      TBB = Last->getOperand(0).getMBB();
      return false;
    }
    if (LastCond >= 0) {
      TBB = Last->getOperand(0).getMBB();
      Cond.push_back(MachineOperand::CreateImm(LastCond));
      return false;
    }
    // A return or a jump through a register.
    return true;
  }

  MachineInstr *SecondLast = Terms[1];
  int SecondCond = getCondOfJump(SecondLast->getOpcode());

  // A conditional jump and `jmp`.
  if (SecondCond >= 0 && Last->getOpcode() == Alm::JMPi) {
    TBB = SecondLast->getOperand(0).getMBB();
    Cond.push_back(MachineOperand::CreateImm(SecondCond));
    FBB = Last->getOperand(0).getMBB();
    return false;
  }

  // Two `jmp`: the second is never reached.
  if (SecondLast->getOpcode() == Alm::JMPi && Last->getOpcode() == Alm::JMPi) {
    TBB = SecondLast->getOperand(0).getMBB();
    if (AllowModify)
      Last->eraseFromParent();
    return false;
  }

  return true;
}

unsigned AlmInstrInfo::removeBranch(MachineBasicBlock &MBB,
                                    int *BytesRemoved) const {
  unsigned Count = 0;
  int Bytes = 0;
  MachineBasicBlock::iterator I = MBB.end();
  while (I != MBB.begin()) {
    --I;
    if (I->isDebugInstr())
      continue;
    if (I->getOpcode() != Alm::JMPi && getCondOfJump(I->getOpcode()) < 0)
      break;
    Bytes += getInstSizeInBytes(*I);
    I->eraseFromParent();
    I = MBB.end();
    ++Count;
  }
  if (BytesRemoved)
    *BytesRemoved = Bytes;
  return Count;
}

unsigned AlmInstrInfo::insertBranch(MachineBasicBlock &MBB,
                                    MachineBasicBlock *TBB,
                                    MachineBasicBlock *FBB,
                                    ArrayRef<MachineOperand> Cond,
                                    const DebugLoc &DL, int *BytesAdded) const {
  assert(TBB && "insertBranch must not be told to insert a fallthrough");
  assert(Cond.size() <= 1 && "A condition is one operand");

  unsigned Count = 0;
  if (Cond.empty()) {
    BuildMI(&MBB, DL, get(Alm::JMPi)).addMBB(TBB);
    Count = 1;
  } else {
    BuildMI(&MBB, DL, get(CondJumps[Cond[0].getImm()])).addMBB(TBB);
    Count = 1;
    if (FBB) {
      BuildMI(&MBB, DL, get(Alm::JMPi)).addMBB(FBB);
      Count = 2;
    }
  }
  if (BytesAdded)
    *BytesAdded = Count * 4;
  return Count;
}

bool AlmInstrInfo::reverseBranchCondition(
    SmallVectorImpl<MachineOperand> &Cond) const {
  assert(Cond.size() == 1 && "A condition is one operand");
  Cond[0].setImm(getOppositeCond(Cond[0].getImm()));
  return false;
}

MachineBasicBlock *
AlmInstrInfo::getBranchDestBlock(const MachineInstr &MI) const {
  return MI.getOperand(0).getMBB();
}

// A jump reaches -32768 to +32767 instructions from itself: 18 bits of
// bytes.
bool AlmInstrInfo::isBranchOffsetInRange(unsigned BranchOpc,
                                         int64_t BrOffset) const {
  return isInt<18>(BrOffset);
}

// The long form of a jump: the address of the target into a register, and a
// jump through it. A free register is found by the scavenger. When none is
// free, `r3` is pushed before, and the jump goes to RestoreBB, which pops it
// and which branch relaxation puts right before NewDestBB:
//
//     push r3                  .LBB0_5:        (RestoreBB)
//     li   .LBB0_5 r3              pop r3
//     lih  .LBB0_5 r3          .LBB0_2:        (NewDestBB)
//     jmp  r3                      ...
//
// The slots of the frame are reached from `fp`, so the push changes none of
// them.
void AlmInstrInfo::insertIndirectBranch(MachineBasicBlock &MBB,
                                        MachineBasicBlock &NewDestBB,
                                        MachineBasicBlock &RestoreBB,
                                        const DebugLoc &DL, int64_t BrOffset,
                                        RegScavenger *RS) const {
  assert(RS && "Branch relaxation of Alm needs the register scavenger");
  assert(MBB.empty() && "The long jump begins a block of its own");

  MachineFunction &MF = *MBB.getParent();
  MachineRegisterInfo &MRI = MF.getRegInfo();

  Register Scratch = MRI.createVirtualRegister(&Alm::GPRRegClass);
  MachineInstr &Load =
      *BuildMI(MBB, MBB.end(), DL, get(Alm::LI32), Scratch).addMBB(&NewDestBB);
  BuildMI(MBB, MBB.end(), DL, get(Alm::JMPr))
      .addReg(Scratch, RegState::Kill);

  RS->enterBasicBlockEnd(MBB);
  Register Reg =
      RS->scavengeRegisterBackwards(Alm::GPRRegClass, Load.getIterator(),
                                    /*RestoreAfter=*/false, /*SPAdj=*/0,
                                    /*AllowSpill=*/false);
  if (Reg) {
    RS->setRegUsed(Reg);
  } else {
    Reg = Alm::R3;
    BuildMI(MBB, Load.getIterator(), DL, get(Alm::PUSHr)).addReg(Alm::R3);
    BuildMI(RestoreBB, RestoreBB.end(), DL, get(Alm::POP), Alm::R3);
    Load.getOperand(1).setMBB(&RestoreBB);
  }

  // The block is reached through a register, so it needs its label even when
  // the block before it falls through into it.
  Load.getOperand(1).getMBB()->setLabelMustBeEmitted();

  MRI.replaceRegWith(Scratch, Reg);
  MRI.clearVirtRegs();
}
