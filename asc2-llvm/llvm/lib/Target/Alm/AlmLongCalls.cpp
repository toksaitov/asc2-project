//===-- AlmLongCalls.cpp - Long calls in a long function --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The calls of a function too long for a thunk of the linker. `call` reaches
// 128 KB each way. ld.lld sends a call that does not reach through a thunk,
// which it places at the start or the end of the section of the call, and
// so a call more than 128 KB from both ends of a long function reaches
// none. In a function longer than LongCallBytes this pass makes each call
// by name a long call, as `-mlong-calls` makes every call:
//
//     call f          becomes          li   f r3
//                                      lih  f r3
//                                      call r3
//
// `r3` is free at every call, as it is in the thunk: the arguments are on
// the stack, and a call keeps none of `r0` to `r3`. The limit leaves 8 KB
// of the reach for the thunks themselves, as getThunkSectionSpacing of
// ld.lld does. The pass runs before branch relaxation, and a function
// shorter than the limit has no jump that relaxation makes longer.
//
// The size of inline assembly is counted in lines, so a directive such as
// `.rept` hides code from the pass. Many functions each shorter than the
// limit can still make a long section; the driver puts each function in a
// section of its own, and ld.lld places a thunk between two of them. Code
// compiled with `-fno-function-sections` into a `.text` longer than about
// 240 KB needs `-mlong-calls`.

#include "Alm.h"
#include "AlmInstrInfo.h"
#include "AlmSubtarget.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/Support/CommandLine.h"

using namespace llvm;

#define DEBUG_TYPE "alm-long-calls"
#define PASS_NAME "Alm long calls in a long function"

static cl::opt<unsigned>
    LongCallBytes("alm-long-call-bytes", cl::Hidden, cl::init(0x20000 - 0x2000),
                  cl::desc("The size of a function in bytes above which "
                           "its calls by name are long"));

namespace {

class AlmLongCalls : public MachineFunctionPass {
public:
  static char ID;

  AlmLongCalls() : MachineFunctionPass(ID) {}

  StringRef getPassName() const override { return PASS_NAME; }

  bool runOnMachineFunction(MachineFunction &MF) override;
};

} // end anonymous namespace

char AlmLongCalls::ID = 0;

INITIALIZE_PASS(AlmLongCalls, DEBUG_TYPE, PASS_NAME, false, false)

FunctionPass *llvm::createAlmLongCalls() { return new AlmLongCalls(); }

bool AlmLongCalls::runOnMachineFunction(MachineFunction &MF) {
  const AlmInstrInfo &TII = *MF.getSubtarget<AlmSubtarget>().getInstrInfo();

  uint64_t Size = 0;
  for (const MachineBasicBlock &MBB : MF)
    for (const MachineInstr &MI : MBB)
      Size += TII.getInstSizeInBytes(MI);
  if (Size <= LongCallBytes)
    return false;

  bool Changed = false;
  for (MachineBasicBlock &MBB : MF) {
    for (MachineInstr &MI : MBB) {
      if (MI.getOpcode() != Alm::CALLi)
        continue;
      MachineOperand &Target = MI.getOperand(0);
      if (!Target.isGlobal() && !Target.isSymbol())
        continue;
      assert(!MI.readsRegister(Alm::R3, /*TRI=*/nullptr) &&
             "A call takes no argument in r3");

      BuildMI(MBB, MI, MI.getDebugLoc(), TII.get(Alm::LI32), Alm::R3)
          .add(Target);
      MI.setDesc(TII.get(Alm::CALLr));
      Target.ChangeToRegister(Alm::R3, /*isDef=*/false, /*isImp=*/false,
                              /*isKill=*/true);
      Changed = true;
    }
  }
  return Changed;
}
