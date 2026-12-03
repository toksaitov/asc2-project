//===-- AlmRegisterInfo.cpp - Alm register information ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The registers of Alm in the code generator: `r0`-`r7` hold the values of a
// program, `r4`-`r7` are kept across a call, and `fp`, `sp` and `lr` keep
// the jobs that the calling convention gives them (asc2-tcc/Readme.md).

#include "AlmRegisterInfo.h"
#include "AlmFrameLowering.h"
#include "AlmSubtarget.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"

using namespace llvm;

#define GET_REGINFO_TARGET_DESC
#include "AlmGenRegisterInfo.inc"

// `lr` holds the return address, and `ip` is the program counter.
AlmRegisterInfo::AlmRegisterInfo()
    : AlmGenRegisterInfo(Alm::LR, /*DwarfFlavour=*/0, /*EHFlavour=*/0,
                         /*PC=*/Alm::IP) {}

// The prologue keeps `fp` and `lr` itself; these are the registers that a
// function saves only when it uses them. CSR is in AlmCallingConv.td.
const MCPhysReg *
AlmRegisterInfo::getCalleeSavedRegs(const MachineFunction *MF) const {
  return CSR_SaveList;
}

const uint32_t *
AlmRegisterInfo::getCallPreservedMask(const MachineFunction &MF,
                                      CallingConv::ID CC) const {
  return CSR_RegMask;
}

// `sp` and `fp` frame the stack, `lr` holds the return address from a call
// until the prologue has saved it, and `ip` and the flags are no place for a
// value. The registers of the array keep their values between the builtins
// of C that name them. The allocator has `r0`-`r7`, or `r0`-`r6` in a
// function whose locals are reached from `r7` (AlmFrameLowering::hasBP).
BitVector AlmRegisterInfo::getReservedRegs(const MachineFunction &MF) const {
  BitVector Reserved(getNumRegs());
  Reserved.set(Alm::SP);
  Reserved.set(Alm::FP);
  Reserved.set(Alm::LR);
  Reserved.set(Alm::IP);
  if (MF.getSubtarget<AlmSubtarget>().getFrameLowering()->hasBP(MF))
    Reserved.set(Alm::R7);
  for (MCPhysReg Reg : Alm::ARRegClass)
    Reserved.set(Reg);
  return Reserved;
}

// Whether MI writes C, Z, S and O each time it runs and reads none of them
// first, so that the flags before it are dead (asc.h). These are `add`,
// `sub`, `cmp`, `and`, `test`, `or`, `xor`, `dotv`, `pop flags`, CMPJNE,
// which becomes `cmp` and `jne`, and a resolved LEA with a displacement
// that is not 0, which becomes `add`. Of the rest that define FLAGS:
//
//   * `adc` and `sbb` read the carry that they set, and a shift reads the
//     flags that a count of 0 leaves (AlmInstrInfo.td);
//   * LEA with a displacement of 0 becomes `mov`, and LEA of a frame index
//     has no displacement yet (AlmInstrInfo::expandPostRAPseudo);
//   * ADJCALLSTACKDOWN and ADJCALLSTACKUP move `sp` only when the frame has
//     no room for the arguments
//     (AlmFrameLowering::eliminateCallFramePseudoInstr);
//   * COPY_BYVAL is a loop of the selection and never comes this far.
//
// `dotm` leaves the flags as they are and does not define FLAGS.
static bool killsFlags(const MachineInstr &MI) {
  switch (MI.getOpcode()) {
  case Alm::ADDrr:
  case Alm::ADDri:
  case Alm::SUBrr:
  case Alm::SUBri:
  case Alm::CMPrr:
  case Alm::CMPri:
  case Alm::ANDrr:
  case Alm::ANDri:
  case Alm::TESTrr:
  case Alm::TESTri:
  case Alm::ORrr:
  case Alm::ORri:
  case Alm::XORrr:
  case Alm::XORri:
  case Alm::DOTV:
  case Alm::POPf:
  case Alm::CMPJNE:
    return true;
  case Alm::LEA:
    return MI.getOperand(1).isReg() && MI.getOperand(2).getImm() != 0;
  default:
    return false;
  }
}

// Whether MI takes the flags that reach it. A read marked undef takes no
// value: the selector marks so the read of a shift whose flags nothing
// reads (AlmTargetLowering::AdjustInstrPostInstrSelection). Such a shift
// still passes the flags on for a count of 0, so the scan in isFlagsLiveAt
// goes on past it to whatever reads them.
static bool readsFlags(const MachineInstr &MI) {
  for (const MachineOperand &MO : MI.operands())
    if (MO.isReg() && MO.getReg() == Alm::FLAGS && MO.readsReg())
      return true;
  return false;
}

// Whether the flags that an instruction at or after I reads were set before
// it, so that an instruction placed before I must not change them. The
// reader may stand in a later block, after a shift by 0 that passes the
// flags on. The list of what is live into a block can lack FLAGS there,
// when the shift's read is undef and the def before it dead, so each block
// that the flags reach is scanned by the same rules, once.
static bool isFlagsLiveAt(const MachineBasicBlock &MBB,
                          MachineBasicBlock::const_iterator I) {
  SmallVector<const MachineBasicBlock *, 8> Work;
  SmallPtrSet<const MachineBasicBlock *, 8> Seen;
  const MachineBasicBlock *B = &MBB;
  for (;;) {
    for (; I != B->end(); ++I) {
      if (readsFlags(*I))
        return true;
      if (killsFlags(*I))
        break;
    }
    if (I == B->end()) {
      for (const MachineBasicBlock *Succ : B->successors()) {
        if (Succ->isLiveIn(Alm::FLAGS))
          return true;
        if (Seen.insert(Succ).second)
          Work.push_back(Succ);
      }
    }
    if (Work.empty())
      return false;
    B = Work.pop_back_val();
    I = B->begin();
  }
}

// Whether an instruction in [From, To) reaches a far slot too: by a frame
// index farther than a displacement reaches or, once that is eliminated,
// by the register that took its place, the only kind that is still
// virtual after the allocator. The register of a far slot is live from its
// `li` to the access, and the scavenger frees a register through a slot of
// its own, of which the frame has as many as one instruction reaches far
// addresses (AlmFrameLowering::processFunctionBeforeFrameFinalized), so the
// registers of the far slots of two instructions must not be live at once.
static bool reachesFarSlot(MachineBasicBlock::iterator From,
                           MachineBasicBlock::iterator To) {
  const MachineFunction &MF = *From->getMF();
  const TargetFrameLowering *TFI = MF.getSubtarget().getFrameLowering();
  for (MachineBasicBlock::iterator I = From; I != To; ++I) {
    if (I->isDebugInstr())
      continue;
    for (unsigned N = 0; N < I->getNumOperands(); ++N) {
      const MachineOperand &MO = I->getOperand(N);
      if (MO.isReg() && MO.getReg().isVirtual())
        return true;
      if (!MO.isFI() || I->getOpcode() == Alm::LEA)
        continue;
      Register FrameReg;
      int64_t Offset =
          TFI->getFrameIndexReference(MF, MO.getIndex(), FrameReg).getFixed() +
          I->getOperand(N + 1).getImm();
      if (!isInt<16>(Offset))
        return true;
    }
  }
  return false;
}

// Where the address of a far slot is formed for an instruction at I: at I
// itself, or, when the flags that `add` would change are live there, before
// the instruction that writes them. Between the two no instruction may
// change FrameReg, or the address would be another, and none may reach a
// far slot of its own. MBB.end() when there is no such place: the flags
// are live on entry to the block, FrameReg changes after they are written,
// or another far slot is reached after they are written.
static MachineBasicBlock::iterator
whereFlagsAreFree(MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
                  Register FrameReg, const TargetRegisterInfo *TRI) {
  if (!isFlagsLiveAt(MBB, I))
    return I;
  MachineBasicBlock::iterator At = I;
  while (At != MBB.begin()) {
    --At;
    if (At->modifiesRegister(FrameReg, TRI))
      break;
    if (killsFlags(*At))
      return reachesFarSlot(At, I) ? MBB.end() : At;
  }
  return MBB.end();
}

// Make the flags that reach I live there, for `push flags` to read. The
// flags may pass a def that the MIR marks dead, as of a shift whose read is
// undef, which leaves them as they were for a count of 0, and they may come
// from an earlier block that FLAGS is not live into. So the last def
// before I is live again and no read after it kills the flags; where the
// block has no def, FLAGS is live into it and each block before it is
// repaired by the same rule. LEA with a displacement of 0 becomes `mov`,
// and LEA of a frame index may (AlmInstrInfo::expandPostRAPseudo), which
// writes no flags: the def of the LEA is live until then, and the repair
// goes on past it to the def before, whose flags `push flags` reads in the
// end.
static void reviveFlags(MachineBasicBlock &MBB,
                        MachineBasicBlock::iterator I,
                        const TargetRegisterInfo *TRI) {
  SmallVector<MachineBasicBlock *, 8> Work;
  MachineBasicBlock *B = &MBB;
  for (;;) {
    bool Found = false;
    while (I != B->begin()) {
      --I;
      I->clearRegisterKills(Alm::FLAGS, TRI);
      if (MachineOperand *Def = I->findRegisterDefOperand(Alm::FLAGS, TRI)) {
        Def->setIsDead(false);
        if (I->getOpcode() != Alm::LEA || killsFlags(*I)) {
          Found = true;
          break;
        }
      }
    }
    if (!Found && !B->isLiveIn(Alm::FLAGS)) {
      B->addLiveIn(Alm::FLAGS);
      for (MachineBasicBlock *Pred : B->predecessors())
        Work.push_back(Pred);
    }
    if (Work.empty())
      return;
    B = Work.pop_back_val();
    I = B->end();
  }
}

// A frame index stands in a memory operand, a register and a displacement,
// and becomes the register that the slot is counted from, `fp`, `sp` or
// `r7` (AlmFrameLowering::getFrameIndexReference), and the distance of the
// slot from it. In LEA, the address of a slot, the distance may be of any
// size: LEA becomes `mov` and `add` later (AlmInstrInfo::expandPostRAPseudo).
// A load or a store of a slot farther than a 16-bit displacement reaches
// goes through a register:
//
//     li  -40000 rS
//     lih -40000 rS
//     add fp rS
//     lr  0(rS) r0
//
// `add` sets the flags, so between a compare and the jump that reads its
// flags, in this block or a later one, the address is formed before the
// compare. When the flags are live on entry to the block, the register
// changes after the compare, or another far slot is reached after it,
// `push flags` and `pop flags` keep them around the `add`.
//
// Inline assembly can name one address in several memory operands, as
// `"+m"` does in two, and each operand of that slot and displacement takes
// the same register. With `r0`-`r6` fixed on the assembly, `r7` is the only
// register left for it.
bool AlmRegisterInfo::eliminateFrameIndex(MachineBasicBlock::iterator II,
                                          int SPAdj, unsigned FIOperandNum,
                                          RegScavenger *RS) const {
  MachineInstr &MI = *II;
  MachineBasicBlock &MBB = *MI.getParent();
  MachineFunction &MF = *MBB.getParent();
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  DebugLoc DL = MI.getDebugLoc();

  int FrameIndex = MI.getOperand(FIOperandNum).getIndex();
  Register FrameReg;
  int64_t Offset = getFrameLowering(MF)
                       ->getFrameIndexReference(MF, FrameIndex, FrameReg)
                       .getFixed();

  // LOCAL_ESCAPE ends with a frame index and no displacement. It gives the
  // place of the slot to llvm.localrecover, which adds it to the address of
  // llvm.frameaddress, `fp`, so the index becomes the offset from `fp`.
  if (MI.getOpcode() == TargetOpcode::LOCAL_ESCAPE) {
    if (FrameReg != Alm::FP)
      report_fatal_error("Alm: llvm.localescape in a realigned frame");
    MI.getOperand(FIOperandNum).ChangeToImmediate(Offset);
    return false;
  }

  int64_t Disp = MI.getOperand(FIOperandNum + 1).getImm();
  Offset += Disp;

  if (isInt<16>(Offset) || MI.getOpcode() == Alm::LEA) {
    MI.getOperand(FIOperandNum).ChangeToRegister(FrameReg, false);
    MI.getOperand(FIOperandNum + 1).ChangeToImmediate(Offset);
    return false;
  }

  MachineBasicBlock::iterator At = whereFlagsAreFree(MBB, II, FrameReg, this);
  bool KeepFlags = At == MBB.end();
  if (KeepFlags) {
    At = II;
    reviveFlags(MBB, At, this);
    BuildMI(MBB, At, DL, TII.get(Alm::PUSHf)).addReg(Alm::FLAGS);
    // `push` has moved `sp` 4 bytes down.
    if (FrameReg == Alm::SP)
      Offset += 4;
  }
  Register Scratch =
      MF.getRegInfo().createVirtualRegister(&Alm::GPRRegClass);
  BuildMI(MBB, At, DL, TII.get(Alm::LI32), Scratch).addImm(Offset);
  BuildMI(MBB, At, DL, TII.get(Alm::ADDrr), Scratch)
      .addReg(Scratch, RegState::Kill)
      .addReg(FrameReg)
      ->addRegisterDead(Alm::FLAGS, this);
  if (KeepFlags)
    BuildMI(MBB, At, DL, TII.get(Alm::POPf), Alm::FLAGS);
  for (unsigned N = FIOperandNum; N < MI.getNumOperands(); ++N) {
    MachineOperand &MO = MI.getOperand(N);
    if (!MO.isFI() || MO.getIndex() != FrameIndex ||
        MI.getOperand(N + 1).getImm() != Disp)
      continue;
    MO.ChangeToRegister(Scratch, /*isDef=*/false, /*isImp=*/false,
                        /*isKill=*/N == FIOperandNum);
    MI.getOperand(N + 1).ChangeToImmediate(0);
  }
  return false;
}

Register AlmRegisterInfo::getFrameRegister(const MachineFunction &MF) const {
  return Alm::FP;
}
