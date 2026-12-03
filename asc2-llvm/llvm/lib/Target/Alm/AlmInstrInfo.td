//===-- AlmInstrInfo.td - Alm instructions -----------------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The instructions of Alm: every row of `INST_ENC_TABLE` in `asc.h`, in its
// order, with the same opcode, the same operands and the syntax of `asa`.
// Assembly lists the source first and the destination last, with no commas.
//
// A name here is the name of `cpu_mnem_code` with the kinds of the operands
// after it where a mnemonic has several forms: `r` for a register, `i` for
// an immediate value, `m` for memory. The patterns that select instructions
// for C are in AlmPatterns.td.

include "AlmInstrFormats.td"

// Operands

// A register of an instruction is one of thirteen. The compiler uses the
// eleven of GPR. `ip` and `flags` have numbers in the same four bits, and a
// person may write them wherever a register goes: `mov flags r0`, `pop ip`.
// So the operand is of the class GPR for the compiler, and the assembler
// takes all thirteen for it.
def AnyRegAsmOperand : AsmOperandClass {
  let Name = "AnyReg";
  let RenderMethod = "addRegOperands";
}

def reg : RegisterOperand<GPR> {
  let ParserMatchClass = AnyRegAsmOperand;
}

class ImmAsmOperand<string name> : AsmOperandClass {
  let Name = name;
  let RenderMethod = "addImmOperands";
  let DiagnosticType = "Invalid"#name;
}

// A number of 32 bits, which only the long form of `li` takes.
def Imm32AsmOperand : ImmAsmOperand<"Imm32">;

def imm32 : Operand<i32> {
  let ParserMatchClass = Imm32AsmOperand;
}

// The immediate value of most instructions: the CPU extends its sign from 16
// to 32 bits, so it is a number from -32768 to 32767.
def SImm16AsmOperand : ImmAsmOperand<"SImm16"> {
  let SuperClasses = [Imm32AsmOperand];
}

def simm16 : Operand<i32>, ImmLeaf<i32, [{ return isInt<16>(Imm); }]> {
  let ParserMatchClass = SImm16AsmOperand;
  let DecoderMethod = "decodeSImm16";
}

// The immediate value of `lih`, 16 bits taken as they are: 0 to 65535.
def uimm16 : Operand<i32>, ImmLeaf<i32, [{ return isUInt<16>(Imm); }]> {
  let ParserMatchClass = ImmAsmOperand<"UImm16">;
}

// The number of `int`: 0 to 255.
def uimm8 : Operand<i32>, ImmLeaf<i32, [{ return isUInt<8>(Imm); }]> {
  let ParserMatchClass = ImmAsmOperand<"UImm8">;
}

// Memory at a register plus a displacement of 16 bits with a sign: `8(fp)`.
// `asa` also takes `(fp)` and `fp` for `0(fp)`.
def MemAsmOperand : AsmOperandClass {
  let Name = "Mem";
  let RenderMethod = "addMemOperands";
  let DiagnosticType = "InvalidMem";
}

def mem : Operand<i32> {
  let MIOperandInfo = (ops GPR:$base, i32imm:$disp);
  let ParserMatchClass = MemAsmOperand;
  let PrintMethod = "printMemOperand";
  let EncoderMethod = "getMemOpValue";
  let DecoderMethod = "decodeMemOperand";
  let OperandType = "OPERAND_MEMORY";
}

// The target of a jump or a call in the immediate form. The operand is the
// distance in bytes from the instruction itself to the target; the
// instruction word holds a quarter of it, the distance in instructions.
def TargetAsmOperand : AsmOperandClass {
  let Name = "Target";
  let RenderMethod = "addImmOperands";
  let DiagnosticType = "InvalidTarget";
}

class AlmTarget<ValueType type> : Operand<type> {
  let ParserMatchClass = TargetAsmOperand;
  let PrintMethod = "printTarget";
  let EncoderMethod = "getTargetOpValue";
  let DecoderMethod = "decodeTarget";
  let OperandType = "OPERAND_PCREL";
}

def brtarget   : AlmTarget<OtherVT>;
def calltarget : AlmTarget<i32>;

// System Instructions
//
// `hlt`, `cli`, `sti`, `iret`, `inb`, `outb` and the two forms of `mov` with
// a control register are privileged: in user mode they raise an exception.

let hasSideEffects = 1 in
def HLT : FmtNone<0x00, (outs), (ins), "hlt">;

def NOP : FmtNone<0x01, (outs), (ins), "nop">;

let hasSideEffects = 1 in {
  def CLI : FmtNone<0x02, (outs), (ins), "cli">;
  def STI : FmtNone<0x03, (outs), (ins), "sti">;

  let isReturn = 1, isTerminator = 1, isBarrier = 1 in
  def IRET : FmtNone<0x04, (outs), (ins), "iret">;

  def INT : FmtI<0x05, (outs), (ins uimm8:$imm), "int">;

  // `inb a b` reads the port whose number is in `a` into `b`, and `outb a b`
  // writes `a` to the port whose number is in `b`.
  def INB  : FmtAB<0x06, (outs reg:$b), (ins reg:$a), "inb">;
  def OUTB : FmtAB<0x07, (outs), (ins reg:$a, reg:$b), "outb">;

  def MFC : FmtAB<0x08, (outs reg:$b), (ins CR:$a), "mov">;
  def MTC : FmtAB<0x09, (outs CR:$b), (ins reg:$a), "mov">;
}

// Load and Store Instructions

let isMoveReg = 1 in
def MOV : FmtAB<0x10, (outs reg:$b), (ins reg:$a), "mov">;

// `li` is the immediate form of `mov`. It extends the sign of its value, and
// `lih` then replaces the upper half of the register and keeps the lower.
let isMoveImm = 1, isReMaterializable = 1, isAsCheapAsAMove = 1 in
def LI : FmtIB<0x10, (outs reg:$b), (ins simm16:$imm), "li">;

let Constraints = "$lhs = $b" in
def LIH : FmtIB<0x11, (outs reg:$b), (ins reg:$lhs, uimm16:$imm), "lih">;

// `li` with a number that does not fit into 16 bits is two instructions:
// `li` with the lower half and `lih` with the upper half.
let Size = 8, isMoveImm = 1, isReMaterializable = 1 in
def LI32 : AlmPseudo<(outs reg:$b), (ins imm32:$imm), "li", "$imm $b">;

let Defs = [SP], Uses = [SP] in {
  let mayStore = 1 in {
    def PUSHr : FmtA<0x12, (outs), (ins reg:$a), "push">;
    def PUSHi : FmtI<0x12, (outs), (ins simm16:$imm), "push">;
  }

  let mayLoad = 1 in
  def POP : FmtB<0x13, (outs reg:$b), (ins), "pop">;

  // `push flags` and `pop flags` keep the flags across an `add` that forms
  // the address of a far stack slot (AlmRegisterInfo::eliminateFrameIndex).
  // A write to `flags` changes only C, Z, S and O.
  let isCodeGenOnly = 1 in {
    let mayStore = 1 in
    def PUSHf : FmtA<0x12, (outs), (ins CCR:$a), "push">;
    let mayLoad = 1 in
    def POPf : FmtB<0x13, (outs CCR:$b), (ins), "pop">;
  }
}

// A store writes the low 4, 2 or 1 bytes of a register.
let mayStore = 1 in {
  def SRm  : FmtStore<0x14, (outs), (ins reg:$a, mem:$mem), "sr">;
  def SRHm : FmtStore<0x15, (outs), (ins reg:$a, mem:$mem), "srh">;
  def SRBm : FmtStore<0x16, (outs), (ins reg:$a, mem:$mem), "srb">;
}

// A load of 2 bytes or of 1 extends the sign, or with `u` fills the upper
// bits with zeros.
let mayLoad = 1 in {
  def LRm   : FmtLoad<0x18, (outs reg:$b), (ins mem:$mem), "lr">;
  def LRHm  : FmtLoad<0x19, (outs reg:$b), (ins mem:$mem), "lrh">;
  def LRBm  : FmtLoad<0x1A, (outs reg:$b), (ins mem:$mem), "lrb">;
  def LRHUm : FmtLoad<0x1D, (outs reg:$b), (ins mem:$mem), "lrhu">;
  def LRBUm : FmtLoad<0x1E, (outs reg:$b), (ins mem:$mem), "lrbu">;
}

// Arithmetic and Logic Instructions

// An instruction that changes register B by its first operand, a register or
// an immediate value: `add r1 r2` adds `r1` to `r2`. The result is in the
// register of the second operand, which `$lhs = $b` tells the compiler.
multiclass Arith<bits<7> opcode, string mnemonic, bit commutes = 0> {
  let Constraints = "$lhs = $b" in {
    let isCommutable = commutes in
    def rr : FmtAB<opcode, (outs reg:$b), (ins reg:$lhs, reg:$a), mnemonic>;
    def ri : FmtIB<opcode, (outs reg:$b), (ins reg:$lhs, simm16:$imm), mnemonic>;
  }
}

// An instruction that only sets the flags by its two operands.
multiclass Compare<bits<7> opcode, string mnemonic> {
  let isCompare = 1 in {
    def rr : FmtAB<opcode, (outs), (ins reg:$a, reg:$b), mnemonic>;
    def ri : FmtIB<opcode, (outs), (ins simm16:$imm, reg:$b), mnemonic>;
  }
}

// An instruction that changes its one register.
class Unary<bits<7> opcode, string mnemonic>
    : FmtB<opcode, (outs reg:$b), (ins reg:$lhs), mnemonic> {
  let Constraints = "$lhs = $b";
}

let Defs = [FLAGS] in {
  defm ADD : Arith<0x20, "add", 1>;
  defm SUB : Arith<0x22, "sub">;

  // The carry flag is the third operand of `adc` and `sbb`.
  let Uses = [FLAGS] in {
    defm ADC : Arith<0x21, "adc", 1>;
    defm SBB : Arith<0x23, "sbb">;
  }

  defm CMP  : Compare<0x24, "cmp">;
  defm AND  : Arith<0x25, "and", 1>;
  defm TEST : Compare<0x26, "test">;
  defm OR   : Arith<0x27, "or", 1>;
  defm XOR  : Arith<0x28, "xor", 1>;

  // The shift count is the low 5 bits of the first operand. A shift by zero
  // leaves the flags as they are, so a shift reads them as well. The selector
  // marks that read undef (AlmTargetLowering::AdjustInstrPostInstrSelection).
  let Uses = [FLAGS], hasPostISelHook = 1 in {
    defm SHL : Arith<0x2A, "shl">;
    defm SHR : Arith<0x2B, "shr">;
    defm SAR : Arith<0x2C, "sar">;
  }
}

// The flags do not change in the rest.
def NOT : Unary<0x29, "not">;

defm MUL : Arith<0x2D, "mul", 1>;

// `dot4 a b c` adds the four products of the signed bytes of `a` and `b` to
// `c`.
let Constraints = "$lhs = $c" in
def DOT4 : FmtABC<0x2E, (outs reg:$c), (ins reg:$lhs, reg:$a, reg:$b), "dot4">;

def POPCNT : FmtAB<0x2F, (outs reg:$b), (ins reg:$a), "popcnt">;

// Jump and Subroutine Control Instructions
//
// A jump or a call takes its target from a register, or in the immediate form
// as a distance from itself.

let isBranch = 1, isTerminator = 1 in {
  let isBarrier = 1 in {
    let isIndirectBranch = 1 in
    def JMPr : FmtA<0x30, (outs), (ins reg:$a), "jmp">;
    def JMPi : FmtRel<0x30, (outs), (ins brtarget:$target), "jmp">;
  }
}

// A call leaves the address of the next instruction in `lr`.
let isCall = 1, Defs = [LR], Uses = [SP] in {
  def CALLr : FmtA<0x31, (outs), (ins reg:$a), "call">;
  def CALLi : FmtRel<0x31, (outs), (ins calltarget:$target), "call">;
}

// `ret` jumps to the address in `lr`.
let isReturn = 1, isTerminator = 1, isBarrier = 1 in
def RET : FmtNone<0x32, (outs), (ins), "ret">;

// The conditions of `cpu_cond_code`, by the flags that the last arithmetic
// instruction has set. The low 4 bits of the opcode are the condition: of a
// jump from 0x40, and from 0x50 of an instruction that stores 1 in a register
// when the condition holds and 0 when it does not.
multiclass Cond<int cond, string name> {
  let Uses = [FLAGS] in {
    let isBranch = 1, isTerminator = 1 in {
      let isIndirectBranch = 1 in
      def J#NAME#r : FmtA<!or(0x40, cond), (outs), (ins reg:$a), "j"#name>;
      def J#NAME#i : FmtRel<!or(0x40, cond), (outs), (ins brtarget:$target),
                            "j"#name>;
    }

    // LLVM has its own SETNE, so the name has the `r` of the register.
    def SET#NAME#r : FmtB<!or(0x50, cond), (outs reg:$b), (ins), "set"#name>;
  }
}

defm E  : Cond<0, "e">;  // equal: the zero flag is set
defm NE : Cond<1, "ne">; // not equal
defm L  : Cond<2, "l">;  // less, with a sign
defm GE : Cond<3, "ge">; // greater or equal, with a sign
defm LE : Cond<4, "le">; // less or equal, with a sign
defm G  : Cond<5, "g">;  // greater, with a sign
defm B  : Cond<6, "b">;  // below, without a sign: the carry flag is set
defm AE : Cond<7, "ae">; // above or equal, without a sign
defm BE : Cond<8, "be">; // below or equal, without a sign
defm A  : Cond<9, "a">;  // above, without a sign

// Instructions of the Array of the Dot Products
//
// The array keeps its weights and inputs between the instructions, so the
// compiler must not move or drop one of them. `dotm` changes register B and
// the registers after it, one for each row.

let hasSideEffects = 1 in {
  def MFA : FmtAB<0x60, (outs reg:$b), (ins AR:$a), "mov">;
  def MTA : FmtAB<0x61, (outs AR:$b), (ins reg:$a), "mov">;

  let Constraints = "$lhs = $b" in {
    let Defs = [FLAGS] in
    def DOTV : FmtB<0x62, (outs reg:$b), (ins reg:$lhs), "dotv">;
    def DOTM : FmtB<0x63, (outs reg:$b), (ins reg:$lhs), "dotm">;
  }

  def LEARN : FmtA<0x64, (outs), (ins reg:$a), "learn">;
  def XSH   : FmtA<0x65, (outs), (ins reg:$a), "xsh">;
}

// `ssat` holds a value between -128 and 127, `usat` between 0 and 127.
def SSAT : Unary<0x66, "ssat">;
def USAT : Unary<0x67, "usat">;
