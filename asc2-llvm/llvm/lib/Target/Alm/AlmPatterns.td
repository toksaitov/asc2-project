//===-- AlmPatterns.td - Alm selection patterns ------------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The patterns that select the instructions of Alm for the operations of
// LLVM. The instruction selector works on a graph of operations, the
// selection DAG. A pattern names a piece of the graph on its left and the
// instruction that computes it on its right. AlmISelLowering.cpp first
// rewrites the operations that the machine does not have into those below.
//
// An arithmetic instruction changes its second operand: `add r1 r2` adds
// `r1` to `r2`. In a pattern `$lhs` is the value that the register holds
// before the instruction, the left operand of the operation.

// Nodes of Alm
//
// The operations that only Alm has. AlmISelLowering.cpp makes them, and the
// patterns below select them.

def SDT_AlmCallSeqStart : SDCallSeqStart<[SDTCisVT<0, i32>, SDTCisVT<1, i32>]>;
def SDT_AlmCallSeqEnd   : SDCallSeqEnd<[SDTCisVT<0, i32>, SDTCisVT<1, i32>]>;
def SDT_AlmCall         : SDTypeProfile<0, -1, [SDTCisVT<0, i32>]>;
def SDT_AlmWrapper      : SDTypeProfile<1, 1, [SDTCisVT<0, i32>,
                                               SDTCisVT<1, i32>]>;
def SDT_AlmCmp          : SDTypeProfile<0, 2, [SDTCisVT<0, i32>,
                                               SDTCisVT<1, i32>]>;
def SDT_AlmBrCC         : SDTypeProfile<0, 2, [SDTCisVT<0, OtherVT>,
                                               SDTCisVT<1, i32>]>;
def SDT_AlmSetCC        : SDTypeProfile<1, 1, [SDTCisVT<0, i32>,
                                               SDTCisVT<1, i32>]>;
def SDT_AlmSelectCC     : SDTypeProfile<1, 3, [SDTCisVT<0, i32>,
                                               SDTCisVT<1, i32>,
                                               SDTCisVT<2, i32>,
                                               SDTCisVT<3, i32>]>;
def SDT_AlmCopyByVal    : SDTypeProfile<0, 4, [SDTCisVT<0, i32>,
                                               SDTCisVT<1, i32>,
                                               SDTCisVT<2, i32>,
                                               SDTCisVT<3, i32>]>;
def SDT_AlmSjLjSetjmp   : SDTypeProfile<1, 1, [SDTCisVT<0, i32>,
                                               SDTCisVT<1, i32>]>;
def SDT_AlmSjLjLongjmp  : SDTypeProfile<0, 1, [SDTCisVT<0, i32>]>;

// The start and the end of the code of one call: the place for the
// arguments is taken from the stack and given back.
def callseq_start : SDNode<"ISD::CALLSEQ_START", SDT_AlmCallSeqStart,
                           [SDNPHasChain, SDNPOutGlue]>;
def callseq_end   : SDNode<"ISD::CALLSEQ_END", SDT_AlmCallSeqEnd,
                           [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue]>;

def AlmCall : SDNode<"AlmISD::CALL", SDT_AlmCall,
                     [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue, SDNPVariadic]>;
def AlmRet  : SDNode<"AlmISD::RET", SDTNone,
                     [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;

// An address that the linker knows: of a global variable, a function, a
// jump table, a label or a constant in memory.
def AlmWrapper : SDNode<"AlmISD::WRAPPER", SDT_AlmWrapper>;

// A comparison sets the flags, and a jump, a `set` instruction or a choice
// between two values reads them. The flags are no value of the graph: the
// two nodes are glued, so that they stay next to each other and no
// instruction between them changes the flags. The number of a condition is
// its number in `cpu_cond_code` of `asc.h`.
def AlmCmp      : SDNode<"AlmISD::CMP", SDT_AlmCmp, [SDNPOutGlue]>;
def AlmBrCC     : SDNode<"AlmISD::BR_CC", SDT_AlmBrCC,
                         [SDNPHasChain, SDNPInGlue]>;
def AlmSetCC    : SDNode<"AlmISD::SET_CC", SDT_AlmSetCC, [SDNPInGlue]>;
def AlmSelectCC : SDNode<"AlmISD::SELECT_CC", SDT_AlmSelectCC, [SDNPInGlue]>;

// A copy of a large structure passed by value into the place of its
// argument: the address of the place, the address of the structure, its
// size, and the number of bytes that one load and one store move.
def AlmCopyByVal : SDNode<"AlmISD::COPY_BYVAL", SDT_AlmCopyByVal,
                          [SDNPHasChain, SDNPMayLoad, SDNPMayStore]>;

// `__builtin_setjmp` and `__builtin_longjmp`, with the address of the
// buffer (AlmISelLowering.cpp).
def AlmSjLjSetjmp  : SDNode<"AlmISD::EH_SJLJ_SETJMP", SDT_AlmSjLjSetjmp,
                            [SDNPHasChain, SDNPSideEffect, SDNPMayStore]>;
def AlmSjLjLongjmp : SDNode<"AlmISD::EH_SJLJ_LONGJMP", SDT_AlmSjLjLongjmp,
                            [SDNPHasChain, SDNPSideEffect, SDNPMayLoad]>;

// Instructions of the Compiler
//
// What the code generator needs and the machine does not have as one
// instruction. Each becomes real instructions before the code is printed,
// and the assembler knows none of them.

class CodeGenPseudo<dag outs, dag ins> : AlmPseudo<outs, ins, "", ""> {
  let AsmString = "";
  let isCodeGenOnly = 1;
}

// Before a call `sub` takes the place for the arguments from the stack, and
// after it `add` gives the place back. The first operand is its size.
let Defs = [SP, FLAGS], Uses = [SP], hasSideEffects = 1 in {
  def ADJCALLSTACKDOWN : CodeGenPseudo<(outs), (ins i32imm:$size, i32imm:$in)>;
  def ADJCALLSTACKUP   : CodeGenPseudo<(outs), (ins i32imm:$size, i32imm:$out)>;
}

def : Pat<(callseq_start timm:$size, timm:$in),
          (ADJCALLSTACKDOWN timm:$size, timm:$in)>;
def : Pat<(callseq_end timm:$size, timm:$out),
          (ADJCALLSTACKUP timm:$size, timm:$out)>;

// The address of a place in the frame of the function: `mov` of the base
// register and `add` of the distance, which sets the flags. The frame is
// laid out after the selection, so the two are written then.
let Size = 8, Defs = [FLAGS] in
def LEA : CodeGenPseudo<(outs reg:$b), (ins mem:$mem)>;

// One of two values by a condition. The machine has no such instruction:
// AlmISelLowering.cpp writes a jump over a copy for it.
let usesCustomInserter = 1, Uses = [FLAGS] in
def SELECT : CodeGenPseudo<(outs reg:$b),
                           (ins reg:$t, reg:$f, i32imm:$cond)>;

def : Pat<(AlmSelectCC GPR:$t, GPR:$f, timm:$cond),
          (SELECT GPR:$t, GPR:$f, timm:$cond)>;

// A copy of memory by a loop of loads and stores. AlmISelLowering.cpp
// writes the loop.
let usesCustomInserter = 1, mayLoad = 1, mayStore = 1, Defs = [FLAGS] in
def COPY_BYVAL : CodeGenPseudo<(outs),
                               (ins reg:$dst, reg:$src, reg:$size,
                                    i32imm:$unit)>;

def : Pat<(AlmCopyByVal GPR:$dst, GPR:$src, GPR:$size, timm:$unit),
          (COPY_BYVAL GPR:$dst, GPR:$src, GPR:$size, timm:$unit)>;

// `cmp 0 rN` and `jne`, the end of the loop of COPY_BYVAL, as one
// terminator. A register that lives out of a block is stored before its
// terminators, and a store to a slot far from `fp` sets the flags; as one
// instruction the two leave no place between them for it. They are written
// after the frame is laid out, by AlmInstrInfo::expandPostRAPseudo.
let isBranch = 1, isTerminator = 1, Size = 8, Defs = [FLAGS] in
def CMPJNE : CodeGenPseudo<(outs), (ins reg:$n, brtarget:$target)>;

// `__builtin_setjmp` gives 0 in `r0`, and 1 when `__builtin_longjmp` comes
// back to it. The second return has `fp` and `sp` as the setjmp left them
// and every other register changed, so the setjmp changes them all: no
// value lives in a register across it, and the function saves `r4`-`r7`
// for its caller. In a function with a base register, it sets `r7` again,
// in 24 bytes more (AlmInstrInfo::getInstSizeInBytes). `__builtin_longjmp`
// ends its block and does not come back. The printer writes both
// (AlmAsmPrinter.cpp).
let Defs = [R0, R1, R2, R3, R4, R5, R6, R7, LR, FLAGS], hasSideEffects = 1,
    mayStore = 1, Size = 24 in
def EH_SJLJ_SETJMP : CodeGenPseudo<(outs), (ins reg:$buf)>;

let isTerminator = 1, isBarrier = 1, hasSideEffects = 1, mayLoad = 1,
    Size = 20 in
def EH_SJLJ_LONGJMP : CodeGenPseudo<(outs), (ins reg:$buf)>;

def : Pat<(AlmSjLjSetjmp GPR:$buf), (EH_SJLJ_SETJMP GPR:$buf)>;
def : Pat<(AlmSjLjLongjmp GPR:$buf), (EH_SJLJ_LONGJMP GPR:$buf)>;

// Numbers and Addresses

// The lower half of a number as `li` takes it, with a sign, and the upper
// half as `lih` takes it, without one.
def LO16 : SDNodeXForm<imm, [{
  return CurDAG->getSignedTargetConstant((int16_t)N->getZExtValue(), SDLoc(N),
                                         MVT::i32);
}]>;

def HI16 : SDNodeXForm<imm, [{
  return CurDAG->getTargetConstant((N->getZExtValue() >> 16) & 0xFFFF,
                                   SDLoc(N), MVT::i32);
}]>;

// A number of 16 bits with a sign is one `li`. Any other is `li` with its
// lower half and `lih` with its upper half.
def : Pat<(i32 simm16:$imm), (LI simm16:$imm)>;
def : Pat<(i32 imm:$imm), (LIH (LI (LO16 imm:$imm)), (HI16 imm:$imm))>;

// An address is known only to the linker, so it always takes both halves.
// `LI32` keeps the two instructions together until they are printed: the
// flat format of a program for Linux has one relocation for the pair.
def : Pat<(AlmWrapper tglobaladdr:$imm),  (LI32 tglobaladdr:$imm)>;
def : Pat<(AlmWrapper texternalsym:$imm), (LI32 texternalsym:$imm)>;
def : Pat<(AlmWrapper tjumptable:$imm),   (LI32 tjumptable:$imm)>;
def : Pat<(AlmWrapper tblockaddress:$imm), (LI32 tblockaddress:$imm)>;
def : Pat<(AlmWrapper tconstpool:$imm),    (LI32 tconstpool:$imm)>;

// Loads and Stores

// Memory is at a register plus a distance of 16 bits with a sign.
// `SelectAddr` in AlmISelDAGToDAG.cpp splits an address into the two.
def addr : ComplexPattern<i32, 2, "SelectAddr", [frameindex], []>;

def : Pat<(i32 (load addr:$mem)), (LRm addr:$mem)>;

// A load of a narrower value fills the register by the sign, with zeros, or
// with anything, in which case zeros do.
def : Pat<(i32 (sextloadi16 addr:$mem)), (LRHm addr:$mem)>;
def : Pat<(i32 (sextloadi8 addr:$mem)),  (LRBm addr:$mem)>;
def : Pat<(i32 (zextloadi16 addr:$mem)), (LRHUm addr:$mem)>;
def : Pat<(i32 (zextloadi8 addr:$mem)),  (LRBUm addr:$mem)>;
def : Pat<(i32 (extloadi16 addr:$mem)),  (LRHUm addr:$mem)>;
def : Pat<(i32 (extloadi8 addr:$mem)),   (LRBUm addr:$mem)>;

def : Pat<(store GPR:$a, addr:$mem),         (SRm GPR:$a, addr:$mem)>;
def : Pat<(truncstorei16 GPR:$a, addr:$mem), (SRHm GPR:$a, addr:$mem)>;
def : Pat<(truncstorei8 GPR:$a, addr:$mem),  (SRBm GPR:$a, addr:$mem)>;

// Arithmetic and Logic

// An operation of two values is the form of its instruction with two
// registers, or the form with an immediate value when the right operand is
// a number of 16 bits with a sign.
multiclass ArithPat<SDPatternOperator node, string inst> {
  def : Pat<(node GPR:$lhs, GPR:$a),
            (!cast<Instruction>(inst#"rr") GPR:$lhs, GPR:$a)>;
  def : Pat<(node GPR:$lhs, simm16:$imm),
            (!cast<Instruction>(inst#"ri") GPR:$lhs, simm16:$imm)>;
}

defm : ArithPat<add, "ADD">;
defm : ArithPat<sub, "SUB">;
defm : ArithPat<and, "AND">;
defm : ArithPat<or,  "OR">;
defm : ArithPat<xor, "XOR">;
defm : ArithPat<shl, "SHL">;
defm : ArithPat<srl, "SHR">;
defm : ArithPat<sra, "SAR">;
defm : ArithPat<mul, "MUL">;

// A value of 64 bits is two registers. Its lower halves are added with
// `add`, which leaves the carry in the flags, and its upper halves with
// `adc`, which adds the carry; `sub` and `sbb` subtract so. The two
// instructions are glued as a comparison and its jump are.
defm : ArithPat<addc, "ADD">;
defm : ArithPat<adde, "ADC">;
defm : ArithPat<subc, "SUB">;
defm : ArithPat<sube, "SBB">;

// `not` is chosen before `xor -1`, which is the same operation.
let AddedComplexity = 5 in
def : Pat<(not GPR:$lhs), (NOT GPR:$lhs)>;

// The lower 16 bits of a value, as an `unsigned short` is read. The mask
// 0xFFFF does not fit an immediate value, and two shifts need no register
// for it.
def : Pat<(and GPR:$lhs, 0xFFFF), (SHRri (SHLri GPR:$lhs, 16), 16)>;

def : Pat<(ctpop GPR:$a), (POPCNT GPR:$a)>;

// Comparisons, Jumps and Calls

// `cmp a b` sets the flags by `b - a`, so the left operand of a comparison
// is the second operand of the instruction.
def : Pat<(AlmCmp GPR:$b, GPR:$a),      (CMPrr GPR:$a, GPR:$b)>;
def : Pat<(AlmCmp GPR:$b, simm16:$imm), (CMPri simm16:$imm, GPR:$b)>;

def : Pat<(br bb:$target),  (JMPi bb:$target)>;
def : Pat<(brind GPR:$a),   (JMPr GPR:$a)>;

// The jump and the `set` instruction of each condition, by its number.
defvar CondNames = ["E", "NE", "L", "GE", "LE", "G", "B", "AE", "BE", "A"];

foreach cond = 0...9 in {
  defvar name = CondNames[cond];
  def : Pat<(AlmBrCC bb:$target, (i32 cond)),
            (!cast<Instruction>("J"#name#"i") bb:$target)>;
  def : Pat<(AlmSetCC (i32 cond)),
            (!cast<Instruction>("SET"#name#"r"))>;
}

// A call of a function by its name, or through a register that holds its
// address.
def : Pat<(AlmCall tglobaladdr:$target),  (CALLi tglobaladdr:$target)>;
def : Pat<(AlmCall texternalsym:$target), (CALLi texternalsym:$target)>;
def : Pat<(AlmCall GPR:$a),               (CALLr GPR:$a)>;

def : Pat<(AlmRet), (RET)>;

// The Array of the Dot Products
//
// The intrinsics of IntrinsicsAlm.td, which the builtins `__builtin_alm_*`
// of C call. `dot4`, `ssat` and `usat` are plain operations on registers.

def : Pat<(int_alm_dot4 GPR:$acc, GPR:$a, GPR:$b),
          (DOT4 GPR:$acc, GPR:$a, GPR:$b)>;
def : Pat<(int_alm_ssat GPR:$lhs), (SSAT GPR:$lhs)>;
def : Pat<(int_alm_usat GPR:$lhs), (USAT GPR:$lhs)>;

def : Pat<(int_alm_dotv GPR:$lhs), (DOTV GPR:$lhs)>;
def : Pat<(int_alm_learn GPR:$a),  (LEARN GPR:$a)>;
def : Pat<(int_alm_xsh GPR:$a),    (XSH GPR:$a)>;

// The registers of the array are not given out by the allocator, so `mov`
// to and from one keeps its number as an immediate operand until the
// registers of the CPU are known: 0-2 for `w0`-`w2` and 4-6 for `x0`-`x2`.
// `expandPostRAPseudo` of AlmInstrInfo.cpp writes the `mov`.
let hasSideEffects = 1 in {
  def ARRAY_SET : CodeGenPseudo<(outs), (ins i32imm:$reg, reg:$a)>;
  def ARRAY_GET : CodeGenPseudo<(outs reg:$b), (ins i32imm:$reg)>;
}

def : Pat<(int_alm_array_set timm:$reg, GPR:$a), (ARRAY_SET timm:$reg, GPR:$a)>;
def : Pat<(int_alm_array_get timm:$reg), (ARRAY_GET timm:$reg)>;

// `dotm` adds to three registers in a row, which the allocator cannot ask
// for, so the sums are always in `r0`, `r1` and `r2`. `Select` of
// AlmISelDAGToDAG.cpp copies the three values in and out.
let hasSideEffects = 1, Uses = [R0, R1, R2], Defs = [R0, R1, R2] in
def DOTM3 : CodeGenPseudo<(outs), (ins)>;
