//===-- AlmISelLowering.cpp - Alm DAG lowering ------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// What Alm can do, told to LLVM, and the lowering of the rest: calls and
// returns by the calling convention of asc2-tcc, comparisons through the
// flags, addresses, `va_start` and `va_arg`, the frame chain, and
// `__builtin_setjmp` and `__builtin_longjmp`.

#include "AlmISelLowering.h"
#include "AlmMachineFunctionInfo.h"
#include "AlmSelectionDAGInfo.h"
#include "AlmSubtarget.h"
#include "MCTargetDesc/AlmMCTargetDesc.h"
#include "llvm/CodeGen/CallingConvLower.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"

using namespace llvm;

#define DEBUG_TYPE "alm-lower"

#define GET_CALLING_CONV_IMPL
#include "AlmGenCallingConv.inc"

// The size of a place for one argument on the stack.
static const unsigned SlotSize = 4;

AlmTargetLowering::AlmTargetLowering(const TargetMachine &TM,
                                     const AlmSubtarget &STI)
    : TargetLowering(TM, STI), Subtarget(STI) {
  // A value is 32 bits in a general register. LLVM widens a narrower value
  // and splits a value of 64 bits into two.
  addRegisterClass(MVT::i32, &Alm::GPRRegClass);
  computeRegisterProperties(STI.getRegisterInfo());

  setStackPointerRegisterToSaveRestore(Alm::SP);
  setMinStackArgumentAlignment(Align(4));
  setMinFunctionAlignment(Align(4));
  setPrefFunctionAlignment(Align(4));

  // The scheduler of SelectionDAG orders the instructions of a block to
  // keep few values in registers at once, as on AVR. LLVM's default,
  // Sched::ILP, takes time superlinear in the length of a block across
  // which a value is kept: 10 s for two runs of 2048 volatile stores around
  // a call whose value is used after them, and 99 s for a run of 8192,
  // where this one takes a third of a second (test/sched.sh). Alm gives no
  // model of its pipeline, so ILP has no latencies to schedule by.
  setSchedulingPreference(Sched::RegPressure);

  // A `set` instruction gives 1 or 0.
  setBooleanContents(ZeroOrOneBooleanContent);

  // An operation is Legal when a pattern in AlmPatterns.td selects it.
  // Expand asks LLVM to write it with other operations, LibCall to call
  // the runtime library, and Custom to call LowerOperation below.

  // Loads of 8 and of 16 bits extend by the sign or with zeros. A value of
  // one bit is kept in a byte.
  for (MVT VT : MVT::integer_valuetypes()) {
    setLoadExtAction(ISD::EXTLOAD, VT, MVT::i1, Promote);
    setLoadExtAction(ISD::SEXTLOAD, VT, MVT::i1, Promote);
    setLoadExtAction(ISD::ZEXTLOAD, VT, MVT::i1, Promote);
  }

  // A register is extended by two shifts.
  setOperationAction(ISD::SIGN_EXTEND_INREG, {MVT::i1, MVT::i8, MVT::i16},
                     Expand);

  // The carry joins the halves of a sum or a difference of 64 bits.
  setOperationAction({ISD::ADDC, ISD::ADDE, ISD::SUBC, ISD::SUBE}, MVT::i32,
                     Legal);

  // A shift of 64 bits by a count that is not a constant is a call.
  setOperationAction({ISD::SHL_PARTS, ISD::SRL_PARTS, ISD::SRA_PARTS},
                     MVT::i32, Expand);

  // `mul` gives the lower 32 bits of a product; the upper 32 bits and a
  // product of 64 bits are calls. The machine does not divide.
  setOperationAction(
      {ISD::MULHS, ISD::MULHU, ISD::SMUL_LOHI, ISD::UMUL_LOHI}, MVT::i32,
      Expand);
  setOperationAction({ISD::SDIV, ISD::UDIV, ISD::SREM, ISD::UREM}, MVT::i32,
                     LibCall);
  setOperationAction({ISD::SDIVREM, ISD::UDIVREM}, MVT::i32, Expand);

  // `popcnt` counts the ones; the other counts are written with it.
  setOperationAction(ISD::CTPOP, MVT::i32, Legal);
  setOperationAction({ISD::CTLZ, ISD::CTTZ, ISD::BSWAP, ISD::ROTL, ISD::ROTR},
                     MVT::i32, Expand);

  // A comparison sets the flags, and its user reads them: a jump, a `set`
  // instruction or a choice between two values. LLVM's operations carry a
  // truth value in a register instead, so every one of them is rewritten
  // with its comparison.
  setOperationAction({ISD::BR_CC, ISD::SETCC, ISD::SELECT_CC}, MVT::i32,
                     Custom);
  setOperationAction(ISD::BRCOND, MVT::Other, Expand);
  setOperationAction(ISD::SELECT, MVT::i32, Expand);

  // A `switch` loads the address of its case from a table and jumps there
  // through a register.
  setOperationAction(ISD::BR_JT, MVT::Other, Expand);

  // An address that the linker knows is loaded with `li` and `lih`.
  setOperationAction({ISD::GlobalAddress, ISD::ExternalSymbol, ISD::JumpTable,
                      ISD::BlockAddress, ISD::ConstantPool},
                     MVT::i32, Custom);

  // `va_list` is a pointer to the next argument on the stack.
  setOperationAction({ISD::VASTART, ISD::VAARG}, MVT::Other, Custom);
  setOperationAction({ISD::VACOPY, ISD::VAEND}, MVT::Other, Expand);

  setOperationAction({ISD::FRAMEADDR, ISD::RETURNADDR}, MVT::i32, Custom);

  // `__builtin_setjmp` and `__builtin_longjmp` keep `fp`, `sp` and the
  // address to come back to in a buffer.
  setOperationAction(ISD::EH_SJLJ_SETJMP, MVT::i32, Custom);
  setOperationAction(ISD::EH_SJLJ_LONGJMP, MVT::Other, Custom);

  // `alloca` moves `sp`.
  setOperationAction(ISD::DYNAMIC_STACKALLOC, MVT::i32, Expand);
  setOperationAction({ISD::STACKSAVE, ISD::STACKRESTORE}, MVT::Other, Expand);

  // `__builtin_trap` calls `abort`.
  setOperationAction(ISD::TRAP, MVT::Other, Expand);

  // The machine has no atomic instruction. AtomicExpand turns each atomic
  // load, store and read-modify-write into a call of `__atomic_*`, which the
  // runtime library makes atomic. A fence orders nothing on one processor
  // that runs its instructions in order; it only keeps the compiler from
  // moving memory accesses across it.
  setMaxAtomicSizeInBitsSupported(0);
  setOperationAction(ISD::ATOMIC_FENCE, MVT::Other, Custom);
}

SDValue AlmTargetLowering::LowerOperation(SDValue Op, SelectionDAG &DAG) const {
  switch (Op.getOpcode()) {
  case ISD::GlobalAddress:
  case ISD::ExternalSymbol:
  case ISD::JumpTable:
  case ISD::BlockAddress:
  case ISD::ConstantPool:
    return LowerAddress(Op, DAG);
  case ISD::BR_CC:
    return LowerBR_CC(Op, DAG);
  case ISD::SETCC:
    return LowerSETCC(Op, DAG);
  case ISD::SELECT_CC:
    return LowerSELECT_CC(Op, DAG);
  case ISD::VASTART:
    return LowerVASTART(Op, DAG);
  case ISD::VAARG:
    return LowerVAARG(Op, DAG);
  case ISD::FRAMEADDR:
    return LowerFRAMEADDR(Op, DAG);
  case ISD::RETURNADDR:
    return LowerRETURNADDR(Op, DAG);
  case ISD::EH_SJLJ_SETJMP:
    return LowerEH_SJLJ_SETJMP(Op, DAG);
  case ISD::EH_SJLJ_LONGJMP:
    return LowerEH_SJLJ_LONGJMP(Op, DAG);
  case ISD::ATOMIC_FENCE:
    return DAG.getNode(ISD::MEMBARRIER, SDLoc(Op), MVT::Other,
                       Op.getOperand(0));
  default:
    llvm_unreachable("An operation that is not marked Custom");
  }
}

// Calls and Returns

// The arguments of the function being compiled are on the stack above the
// frame, the first one at the lowest address. Each is given a fixed place
// by its distance from `sp` at the entry and is loaded from there.
//
// An argument of more than one slot, an `i64` or a vector, comes in parts,
// one per slot. Its place is one object over all its slots, and each part
// is loaded at its offset in it. The generic code reuses the place of an
// argument as its local copy at -O0 when the sizes of the two are equal; a
// place of one slot for the first part of a `<4 x i8>` would pass for the
// whole vector, whose elements lie in four slots.
SDValue AlmTargetLowering::LowerFormalArguments(
    SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::InputArg> &Ins, const SDLoc &DL,
    SelectionDAG &DAG, SmallVectorImpl<SDValue> &InVals) const {
  MachineFunction &MF = DAG.getMachineFunction();
  MachineFrameInfo &MFI = MF.getFrameInfo();

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeFormalArguments(Ins, CC_Alm);

  for (unsigned I = 0, E = ArgLocs.size(); I != E; ++I) {
    CCValAssign &VA = ArgLocs[I];
    assert(VA.isMemLoc() && "Every argument is on the stack");

    // A structure passed by value lies in the place of the argument itself,
    // and the function may change it there.
    ISD::ArgFlagsTy Flags = Ins[I].Flags;
    if (Flags.isByVal()) {
      // An empty structure still has its slot of 4 bytes.
      unsigned Size = Flags.getByValSize();
      if (Size == 0)
        Size = SlotSize;
      int FI = MFI.CreateFixedObject(Size, VA.getLocMemOffset(), false);
      InVals.push_back(DAG.getFrameIndex(FI, MVT::i32));
      continue;
    }

    unsigned Last = I;
    while (Last + 1 != E && Ins[Last + 1].OrigArgIndex == Ins[I].OrigArgIndex)
      ++Last;
    unsigned Base = VA.getLocMemOffset();
    unsigned Size = ArgLocs[Last].getLocMemOffset() + SlotSize - Base;
    int FI = MFI.CreateFixedObject(Size, Base, true);
    SDValue FIN = DAG.getFrameIndex(FI, MVT::i32);
    for (; I <= Last; ++I) {
      unsigned Off = ArgLocs[I].getLocMemOffset() - Base;
      SDValue Ptr = DAG.getMemBasePlusOffset(FIN, TypeSize::getFixed(Off), DL);
      InVals.push_back(
          DAG.getLoad(ArgLocs[I].getLocVT(), DL, Chain, Ptr,
                      MachinePointerInfo::getFixedStack(MF, FI, Off)));
    }
    I = Last;
  }

  // The arguments without names follow the named ones.
  if (IsVarArg) {
    int FI = MFI.CreateFixedObject(SlotSize, CCInfo.getStackSize(), true);
    MF.getInfo<AlmMachineFunctionInfo>()->setVarArgsFrameIndex(FI);
  }

  return Chain;
}

// The largest structure passed by value that is copied without a loop.
static const unsigned MaxInlineByVal = 64;

// A call: the place for the arguments is taken from the stack, each
// argument is stored at its distance from `sp`, the function is called,
// the place is given back, and the result is copied from `r0` and `r1`.
SDValue AlmTargetLowering::LowerCall(TargetLowering::CallLoweringInfo &CLI,
                                     SmallVectorImpl<SDValue> &InVals) const {
  SelectionDAG &DAG = CLI.DAG;
  SDLoc &DL = CLI.DL;
  SmallVectorImpl<ISD::OutputArg> &Outs = CLI.Outs;
  SmallVectorImpl<SDValue> &OutVals = CLI.OutVals;
  SDValue Chain = CLI.Chain;
  SDValue Callee = CLI.Callee;
  MachineFunction &MF = DAG.getMachineFunction();

  // A call is never turned into a jump: the caller removes the arguments.
  CLI.IsTailCall = false;

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CLI.CallConv, CLI.IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeCallOperands(Outs, CC_Alm);
  unsigned NumBytes = CCInfo.getStackSize();

  Chain = DAG.getCALLSEQ_START(Chain, NumBytes, 0, DL);
  SDValue StackPtr = DAG.getCopyFromReg(Chain, DL, Alm::SP, MVT::i32);

  SmallVector<SDValue, 8> Stores;
  for (unsigned I = 0, E = ArgLocs.size(); I != E; ++I) {
    CCValAssign &VA = ArgLocs[I];
    assert(VA.isMemLoc() && "Every argument is on the stack");

    SDValue Address =
        DAG.getNode(ISD::ADD, DL, MVT::i32, StackPtr,
                    DAG.getIntPtrConstant(VA.getLocMemOffset(), DL));

    // A structure passed by value is copied into the place of the argument
    // with loads and stores. A call of `memcpy` here would write its own
    // arguments over the ones already stored. A small structure is copied
    // by a line of loads and stores, a large one by a loop of them: a line
    // for 64 KB would be 16384 pairs, and the function would outgrow the
    // reach of a jump.
    ISD::ArgFlagsTy Flags = Outs[I].Flags;
    if (Flags.isByVal()) {
      unsigned ByValSize = Flags.getByValSize();
      SDValue Size = DAG.getConstant(ByValSize, DL, MVT::i32);
      Align Alignment = Flags.getNonZeroByValAlign();
      if (ByValSize > MaxInlineByVal) {
        unsigned Unit = std::min<uint64_t>(Alignment.value(), 4);
        while (ByValSize % Unit != 0)
          Unit /= 2;
        SDValue Ops[] = {Chain, Address, OutVals[I], Size,
                         DAG.getTargetConstant(Unit, DL, MVT::i32)};
        Stores.push_back(
            DAG.getNode(AlmISD::COPY_BYVAL, DL, MVT::Other, Ops));
        continue;
      }
      Stores.push_back(DAG.getMemcpy(
          Chain, DL, Address, OutVals[I], Size, Alignment, Alignment,
          /*isVol=*/false, /*AlwaysInline=*/true, /*CI=*/nullptr, std::nullopt,
          MachinePointerInfo(), MachinePointerInfo()));
      continue;
    }

    Stores.push_back(DAG.getStore(
        Chain, DL, OutVals[I], Address,
        MachinePointerInfo::getStack(MF, VA.getLocMemOffset())));
  }
  if (!Stores.empty())
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);

  // A function known by its name is the operand of `call` itself, which
  // reaches 128 KB to either side. With `-mlong-calls` its address is
  // loaded into a register, and the call goes through the register to any
  // address. A pointer to a function is in a register already.
  bool IsName = true;
  if (auto *G = dyn_cast<GlobalAddressSDNode>(Callee))
    Callee = DAG.getTargetGlobalAddress(G->getGlobal(), DL, MVT::i32);
  else if (auto *E = dyn_cast<ExternalSymbolSDNode>(Callee))
    Callee = DAG.getTargetExternalSymbol(E->getSymbol(), MVT::i32);
  else
    IsName = false;
  if (IsName && Subtarget.useLongCalls())
    Callee = DAG.getNode(AlmISD::WRAPPER, DL, MVT::i32, Callee);

  // The mask names the registers that the function gives back unchanged.
  const uint32_t *Mask =
      Subtarget.getRegisterInfo()->getCallPreservedMask(MF, CLI.CallConv);
  SDValue Ops[] = {Chain, Callee, DAG.getRegisterMask(Mask)};
  Chain = DAG.getNode(AlmISD::CALL, DL, DAG.getVTList(MVT::Other, MVT::Glue),
                      Ops);
  SDValue Glue = Chain.getValue(1);

  Chain = DAG.getCALLSEQ_END(Chain, NumBytes, 0, Glue, DL);
  Glue = Chain.getValue(1);

  SmallVector<CCValAssign, 2> RVLocs;
  CCState RetCCInfo(CLI.CallConv, CLI.IsVarArg, MF, RVLocs, *DAG.getContext());
  RetCCInfo.AnalyzeCallResult(CLI.Ins, RetCC_Alm);

  for (CCValAssign &VA : RVLocs) {
    Chain = DAG.getCopyFromReg(Chain, DL, VA.getLocReg(), VA.getValVT(), Glue)
                .getValue(1);
    Glue = Chain.getValue(2);
    InVals.push_back(Chain.getValue(0));
  }

  return Chain;
}

// A result that does not fit `r0` and `r1` is returned through memory: LLVM
// then adds the hidden argument with the address of its place.
bool AlmTargetLowering::CanLowerReturn(
    CallingConv::ID CallConv, MachineFunction &MF, bool IsVarArg,
    const SmallVectorImpl<ISD::OutputArg> &Outs, LLVMContext &Context,
    const Type *RetTy) const {
  SmallVector<CCValAssign, 2> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, RVLocs, Context);
  return CCInfo.CheckReturn(Outs, RetCC_Alm);
}

SDValue
AlmTargetLowering::LowerReturn(SDValue Chain, CallingConv::ID CallConv,
                               bool IsVarArg,
                               const SmallVectorImpl<ISD::OutputArg> &Outs,
                               const SmallVectorImpl<SDValue> &OutVals,
                               const SDLoc &DL, SelectionDAG &DAG) const {
  SmallVector<CCValAssign, 2> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, DAG.getMachineFunction(), RVLocs,
                 *DAG.getContext());
  CCInfo.AnalyzeReturn(Outs, RetCC_Alm);

  // The registers of the result are operands of the return, so they are
  // known to be live at the end of the function.
  SDValue Glue;
  SmallVector<SDValue, 4> RetOps(1, Chain);
  for (unsigned I = 0, E = RVLocs.size(); I != E; ++I) {
    CCValAssign &VA = RVLocs[I];
    Chain = DAG.getCopyToReg(Chain, DL, VA.getLocReg(), OutVals[I], Glue);
    Glue = Chain.getValue(1);
    RetOps.push_back(DAG.getRegister(VA.getLocReg(), VA.getLocVT()));
  }

  RetOps[0] = Chain;
  if (Glue.getNode())
    RetOps.push_back(Glue);
  return DAG.getNode(AlmISD::RET, DL, MVT::Other, RetOps);
}

// Addresses

// The address of a global variable, a function, a jump table, a label or a
// constant in memory. The wrapper marks it as a value for `li` and `lih`.
SDValue AlmTargetLowering::LowerAddress(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue Target;

  if (auto *G = dyn_cast<GlobalAddressSDNode>(Op))
    Target = DAG.getTargetGlobalAddress(G->getGlobal(), DL, MVT::i32,
                                        G->getOffset());
  else if (auto *E = dyn_cast<ExternalSymbolSDNode>(Op))
    Target = DAG.getTargetExternalSymbol(E->getSymbol(), MVT::i32);
  else if (auto *J = dyn_cast<JumpTableSDNode>(Op))
    Target = DAG.getTargetJumpTable(J->getIndex(), MVT::i32);
  else if (auto *B = dyn_cast<BlockAddressSDNode>(Op))
    Target = DAG.getTargetBlockAddress(B->getBlockAddress(), MVT::i32,
                                       B->getOffset());
  else {
    auto *C = cast<ConstantPoolSDNode>(Op);
    Target = DAG.getTargetConstantPool(C->getConstVal(), MVT::i32,
                                       C->getAlign(), C->getOffset());
  }

  return DAG.getNode(AlmISD::WRAPPER, DL, MVT::i32, Target);
}

// Comparisons

// The condition of the machine for a comparison of LLVM. Each of the ten
// has its jump, so no comparison needs its operands swapped.
static AlmCC::CondCode getCondCode(ISD::CondCode CC) {
  switch (CC) {
  case ISD::SETEQ:
    return AlmCC::E;
  case ISD::SETNE:
    return AlmCC::NE;
  case ISD::SETLT:
    return AlmCC::L;
  case ISD::SETGE:
    return AlmCC::GE;
  case ISD::SETLE:
    return AlmCC::LE;
  case ISD::SETGT:
    return AlmCC::G;
  case ISD::SETULT:
    return AlmCC::B;
  case ISD::SETUGE:
    return AlmCC::AE;
  case ISD::SETULE:
    return AlmCC::BE;
  case ISD::SETUGT:
    return AlmCC::A;
  default:
    llvm_unreachable("A comparison of integers has one of ten conditions");
  }
}

// The comparison of two values: the `cmp` that sets the flags, as glue for
// the node that reads them, and the number of the condition for that node.
static SDValue getCompare(SDValue LHS, SDValue RHS, ISD::CondCode CC,
                          const SDLoc &DL, SelectionDAG &DAG, SDValue &Cond) {
  Cond = DAG.getTargetConstant(getCondCode(CC), DL, MVT::i32);
  return DAG.getNode(AlmISD::CMP, DL, MVT::Glue, LHS, RHS);
}

// `if (a < b) goto L` is `cmp` and a conditional jump.
SDValue AlmTargetLowering::LowerBR_CC(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue Chain = Op.getOperand(0);
  ISD::CondCode CC = cast<CondCodeSDNode>(Op.getOperand(1))->get();
  SDValue Dest = Op.getOperand(4);

  SDValue Cond;
  SDValue Flags =
      getCompare(Op.getOperand(2), Op.getOperand(3), CC, DL, DAG, Cond);
  return DAG.getNode(AlmISD::BR_CC, DL, MVT::Other, Chain, Dest, Cond, Flags);
}

// `x = a < b` is `cmp` and a `set` instruction.
SDValue AlmTargetLowering::LowerSETCC(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  ISD::CondCode CC = cast<CondCodeSDNode>(Op.getOperand(2))->get();

  SDValue Cond;
  SDValue Flags =
      getCompare(Op.getOperand(0), Op.getOperand(1), CC, DL, DAG, Cond);
  return DAG.getNode(AlmISD::SET_CC, DL, MVT::i32, Cond, Flags);
}

// `x = a < b ? t : f` is `cmp` and the instruction SELECT of the compiler.
SDValue AlmTargetLowering::LowerSELECT_CC(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  ISD::CondCode CC = cast<CondCodeSDNode>(Op.getOperand(4))->get();

  SDValue Cond;
  SDValue Flags =
      getCompare(Op.getOperand(0), Op.getOperand(1), CC, DL, DAG, Cond);
  return DAG.getNode(AlmISD::SELECT_CC, DL, MVT::i32, Op.getOperand(2),
                     Op.getOperand(3), Cond, Flags);
}

// COPY_BYVAL is written as a loop that moves one unit of 4, 2 or 1 bytes
// at a time, from the first to the last:
//
//     Head:   ...                         falls through
//     Loop:   s, d, n = src, dst, size from Head, s2, d2, n2 from Loop
//             lr 0(s) t
//             sr t 0(d)
//             s2 = s + unit
//             d2 = d + unit
//             n2 = n - unit
//             cmp 0 n2
//             jne Loop
//     Sink:   ...
//
// The size is a whole number of units and never 0, so `n2` comes to 0 at
// the end of the structure, and `jne` falls through. `jne` tests the flags
// of `cmp`, not of `sub`, and the two are one terminator, CMPJNE, until the
// frame is laid out: `s2`, `d2` and `n2` live on into the next turn, the
// allocator may store them to their slots just before the terminators, and
// a slot more than 32 KB from `fp` is reached by an `add`, which sets the
// flags.
static MachineBasicBlock *emitCopyByVal(MachineInstr &MI,
                                        MachineBasicBlock *MBB,
                                        const TargetInstrInfo &TII) {
  DebugLoc DL = MI.getDebugLoc();
  MachineFunction *MF = MBB->getParent();
  MachineRegisterInfo &MRI = MF->getRegInfo();
  const TargetRegisterClass *RC = &Alm::GPRRegClass;
  MachineFunction::iterator Next = ++MBB->getIterator();

  Register Dst = MI.getOperand(0).getReg();
  Register Src = MI.getOperand(1).getReg();
  Register Size = MI.getOperand(2).getReg();
  int64_t Unit = MI.getOperand(3).getImm();
  unsigned Load = Unit == 4 ? Alm::LRm : Unit == 2 ? Alm::LRHUm : Alm::LRBUm;
  unsigned Store = Unit == 4 ? Alm::SRm : Unit == 2 ? Alm::SRHm : Alm::SRBm;

  MachineBasicBlock *Head = MBB;
  MachineBasicBlock *Loop = MF->CreateMachineBasicBlock(MBB->getBasicBlock());
  MachineBasicBlock *Sink = MF->CreateMachineBasicBlock(MBB->getBasicBlock());
  MF->insert(Next, Loop);
  MF->insert(Next, Sink);

  // The copy lies inside the sequence of a call, so the new blocks begin
  // with the place of its arguments taken from the stack.
  unsigned CallFrameSize = TII.getCallFrameSizeAt(MI);
  Loop->setCallFrameSize(CallFrameSize);
  Sink->setCallFrameSize(CallFrameSize);

  Sink->splice(Sink->begin(), Head,
               std::next(MachineBasicBlock::iterator(MI)), Head->end());
  Sink->transferSuccessorsAndUpdatePHIs(Head);

  Head->addSuccessor(Loop);
  Loop->addSuccessor(Loop);
  Loop->addSuccessor(Sink);

  Register S = MRI.createVirtualRegister(RC);
  Register D = MRI.createVirtualRegister(RC);
  Register N = MRI.createVirtualRegister(RC);
  Register S2 = MRI.createVirtualRegister(RC);
  Register D2 = MRI.createVirtualRegister(RC);
  Register N2 = MRI.createVirtualRegister(RC);
  Register T = MRI.createVirtualRegister(RC);

  BuildMI(Loop, DL, TII.get(Alm::PHI), S)
      .addReg(Src).addMBB(Head).addReg(S2).addMBB(Loop);
  BuildMI(Loop, DL, TII.get(Alm::PHI), D)
      .addReg(Dst).addMBB(Head).addReg(D2).addMBB(Loop);
  BuildMI(Loop, DL, TII.get(Alm::PHI), N)
      .addReg(Size).addMBB(Head).addReg(N2).addMBB(Loop);
  BuildMI(Loop, DL, TII.get(Load), T).addReg(S).addImm(0);
  BuildMI(Loop, DL, TII.get(Store)).addReg(T).addReg(D).addImm(0);
  BuildMI(Loop, DL, TII.get(Alm::ADDri), S2).addReg(S).addImm(Unit);
  BuildMI(Loop, DL, TII.get(Alm::ADDri), D2).addReg(D).addImm(Unit);
  BuildMI(Loop, DL, TII.get(Alm::SUBri), N2).addReg(N).addImm(Unit);
  BuildMI(Loop, DL, TII.get(Alm::CMPJNE)).addReg(N2).addMBB(Loop);

  MI.eraseFromParent();
  return Sink;
}

// A shift reads the flags for a count of 0, which leaves them as they are
// (AlmInstrInfo.td). When nothing reads the flags that the shift sets, its
// def of FLAGS is dead and the flags that reach it are of no use: its read
// is marked undef, so the flags need not be live before it, nor be set at
// all. The read of a shift whose flags are live stays. A shift has no glue,
// so InstrEmitter has marked each def of FLAGS of a selected shift dead
// before this hook. A shift written in MIR, as in
// test/codegen/frames/flags.mir, may read the flags.
void AlmTargetLowering::AdjustInstrPostInstrSelection(MachineInstr &MI,
                                                      SDNode *Node) const {
  if (MI.findRegisterDefOperand(Alm::FLAGS, /*TRI=*/nullptr)->isDead())
    MI.findRegisterUseOperand(Alm::FLAGS, /*TRI=*/nullptr)->setIsUndef();
}

// SELECT is written as a jump over a copy:
//
//     Head:   ...
//             j<cond> Sink
//     Copy:                       falls through
//     Sink:   b = t from Head, f from Copy
//
// The last line is a phi, which later becomes a `mov` in each of the two
// blocks before.
MachineBasicBlock *
AlmTargetLowering::EmitInstrWithCustomInserter(MachineInstr &MI,
                                               MachineBasicBlock *MBB) const {
  static const unsigned JumpOpcodes[] = {
      Alm::JEi, Alm::JNEi, Alm::JLi, Alm::JGEi,  Alm::JLEi,
      Alm::JGi, Alm::JBi,  Alm::JAEi, Alm::JBEi, Alm::JAi};

  const TargetInstrInfo &TII = *Subtarget.getInstrInfo();
  if (MI.getOpcode() == Alm::COPY_BYVAL)
    return emitCopyByVal(MI, MBB, TII);
  assert(MI.getOpcode() == Alm::SELECT && "Only SELECT is written here");

  DebugLoc DL = MI.getDebugLoc();
  MachineFunction *MF = MBB->getParent();
  MachineFunction::iterator Next = ++MBB->getIterator();

  MachineBasicBlock *Head = MBB;
  MachineBasicBlock *Copy = MF->CreateMachineBasicBlock(MBB->getBasicBlock());
  MachineBasicBlock *Sink = MF->CreateMachineBasicBlock(MBB->getBasicBlock());
  MF->insert(Next, Copy);
  MF->insert(Next, Sink);

  // A SELECT may come between the start and the end of a call, as when it
  // makes an argument; the new blocks are then inside the call's frame.
  unsigned CallFrameSize = TII.getCallFrameSizeAt(MI);
  Copy->setCallFrameSize(CallFrameSize);
  Sink->setCallFrameSize(CallFrameSize);

  // What follows SELECT in its block goes to Sink, with the block's
  // successors.
  Sink->splice(Sink->begin(), Head,
               std::next(MachineBasicBlock::iterator(MI)), Head->end());
  Sink->transferSuccessorsAndUpdatePHIs(Head);

  Head->addSuccessor(Copy);
  Head->addSuccessor(Sink);
  Copy->addSuccessor(Sink);

  BuildMI(Head, DL, TII.get(JumpOpcodes[MI.getOperand(3).getImm()]))
      .addMBB(Sink);

  BuildMI(*Sink, Sink->begin(), DL, TII.get(Alm::PHI),
          MI.getOperand(0).getReg())
      .addReg(MI.getOperand(1).getReg())
      .addMBB(Head)
      .addReg(MI.getOperand(2).getReg())
      .addMBB(Copy);

  MI.eraseFromParent();
  return Sink;
}

// Variable Arguments

// `va_start` stores the address of the first argument without a name.
SDValue AlmTargetLowering::LowerVASTART(SDValue Op, SelectionDAG &DAG) const {
  MachineFunction &MF = DAG.getMachineFunction();
  int FI = MF.getInfo<AlmMachineFunctionInfo>()->getVarArgsFrameIndex();
  const Value *SV = cast<SrcValueSDNode>(Op.getOperand(2))->getValue();

  return DAG.getStore(Op.getOperand(0), SDLoc(Op),
                      DAG.getFrameIndex(FI, MVT::i32), Op.getOperand(1),
                      MachinePointerInfo(SV));
}

// `va_arg` reads one word at the pointer and moves the pointer to the next
// word. A value of 64 bits comes here as two words, the lower half first.
// It is not aligned to 8 bytes on the stack, so LLVM's own expansion, which
// aligns the pointer by the type, is not used.
SDValue AlmTargetLowering::LowerVAARG(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue Chain = Op.getOperand(0);
  SDValue List = Op.getOperand(1);
  const Value *SV = cast<SrcValueSDNode>(Op.getOperand(2))->getValue();

  SDValue Address =
      DAG.getLoad(MVT::i32, DL, Chain, List, MachinePointerInfo(SV));
  SDValue Next = DAG.getNode(ISD::ADD, DL, MVT::i32, Address,
                             DAG.getConstant(SlotSize, DL, MVT::i32));
  Chain = DAG.getStore(Address.getValue(1), DL, Next, List,
                       MachinePointerInfo(SV));

  return DAG.getLoad(Op.getValueType(), DL, Chain, Address,
                     MachinePointerInfo());
}

// The Frame Chain
//
// `fp` points to the saved `fp` of the caller, and the return address is
// one word above it: asc2-tcc/Readme.md. A function that asks for either
// must keep `fp`, which the two marks below tell the frame's code.

SDValue AlmTargetLowering::LowerFRAMEADDR(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  DAG.getMachineFunction().getFrameInfo().setFrameAddressIsTaken(true);

  SDValue Frame = DAG.getCopyFromReg(DAG.getEntryNode(), DL, Alm::FP, MVT::i32);
  for (unsigned Depth = Op.getConstantOperandVal(0); Depth != 0; --Depth)
    Frame = DAG.getLoad(MVT::i32, DL, DAG.getEntryNode(), Frame,
                        MachinePointerInfo());
  return Frame;
}

SDValue AlmTargetLowering::LowerRETURNADDR(SDValue Op,
                                           SelectionDAG &DAG) const {
  SDLoc DL(Op);
  DAG.getMachineFunction().getFrameInfo().setReturnAddressIsTaken(true);

  SDValue Frame = LowerFRAMEADDR(Op, DAG);
  SDValue Address = DAG.getNode(ISD::ADD, DL, MVT::i32, Frame,
                                DAG.getConstant(SlotSize, DL, MVT::i32));
  return DAG.getLoad(MVT::i32, DL, DAG.getEntryNode(), Address,
                     MachinePointerInfo());
}

// __builtin_setjmp and __builtin_longjmp
//
// The buffer is five words, as in GCC. Clang stores `fp` in the first and
// `sp` in the third before the setjmp. EH_SJLJ_SETJMP stores the address to
// come back to in the second and gives 0; EH_SJLJ_LONGJMP loads `fp` and
// `sp` and jumps to that address, where the setjmp gives 1. The printer
// writes the two (AlmAsmPrinter.cpp). The last two words are not used.
//
// The setjmp comes back from the longjmp with every register but `fp` and
// `sp` changed, so the allocator keeps each value that lives across it in a
// slot of the frame. Two values that share a slot, one after the other,
// would let the code between the setjmp and the longjmp write over a value
// read after the longjmp. The function is marked as one that calls a
// function that returns twice, as `setjmp` does, and the passes that share
// slots and merge registers skip it.
SDValue AlmTargetLowering::LowerEH_SJLJ_SETJMP(SDValue Op,
                                              SelectionDAG &DAG) const {
  DAG.getMachineFunction().setExposesReturnsTwice(true);
  return DAG.getNode(AlmISD::EH_SJLJ_SETJMP, SDLoc(Op),
                     DAG.getVTList(MVT::i32, MVT::Other), Op.getOperand(0),
                     Op.getOperand(1));
}

SDValue AlmTargetLowering::LowerEH_SJLJ_LONGJMP(SDValue Op,
                                               SelectionDAG &DAG) const {
  return DAG.getNode(AlmISD::EH_SJLJ_LONGJMP, SDLoc(Op), MVT::Other,
                     Op.getOperand(0), Op.getOperand(1));
}

// What the Optimizer Asks

EVT AlmTargetLowering::getSetCCResultType(const DataLayout &DL,
                                          LLVMContext &Context,
                                          EVT VT) const {
  if (!VT.isVector())
    return MVT::i32;
  return VT.changeVectorElementTypeToInteger();
}

// An instruction reaches memory at a register plus a number of 16 bits
// with a sign. It cannot name a global variable, and it cannot add two
// registers.
bool AlmTargetLowering::isLegalAddressingMode(const DataLayout &DL,
                                              const AddrMode &AM, Type *Ty,
                                              unsigned AddrSpace,
                                              Instruction *I) const {
  if (AM.BaseGV || !isInt<16>(AM.BaseOffs))
    return false;
  return AM.Scale == 0 || (AM.Scale == 1 && !AM.HasBaseReg);
}

// Inline Assembly

// The operand `r` is any general register. The clobber `cc` is the
// register `flags`, which a compare and the jump after it share: LLVM
// would drop a name it does not know, and the flags would seem to survive
// the assembly. LLVM itself finds a register named in braces, `{r7}` or
// `{flags}`, the numbers of `i` and `n`, and, with the instruction
// selector, the memory of `m`.
std::pair<unsigned, const TargetRegisterClass *>
AlmTargetLowering::getRegForInlineAsmConstraint(const TargetRegisterInfo *TRI,
                                                StringRef Constraint,
                                                MVT VT) const {
  if (Constraint == "r")
    return std::make_pair(0U, &Alm::GPRRegClass);
  if (Constraint == "{cc}")
    return std::make_pair(unsigned(Alm::FLAGS), &Alm::CCRRegClass);
  return TargetLowering::getRegForInlineAsmConstraint(TRI, Constraint, VT);
}
