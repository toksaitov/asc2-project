//===-- AlmInstrFormats.td - Alm instruction formats -------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The formats of the 32-bit instruction word, as `asc.h` describes them:
//
//     bits  7:0   opcode; bit 7 selects the immediate form of an instruction
//     bits 11:8   register B, the second operand in assembly
//     bits 15:12  register A, the first operand in assembly
//     bits 31:16  16-bit immediate value
//
// A field that an instruction does not use is zero. A format is named after
// the member of `cpu_inst_fmt` that has its operands, and it names them in
// the order of the assembly line. An instruction gives its operands the names
// of the format, and TableGen puts each into the field of the same name.

// An instruction reads and writes its operands and nothing else, unless its
// definition says otherwise.
class AlmInst<bits<7> opcode, bit imm_form, dag outs, dag ins, string mnemonic,
              string operands>
    : Instruction {
  field bits<32> Inst;

  let Namespace = "Alm";
  let Size = 4;
  let OutOperandList = outs;
  let InOperandList = ins;
  let AsmString = !if(!empty(operands), mnemonic, mnemonic#"\t"#operands);

  let hasSideEffects = 0;
  let mayLoad = 0;
  let mayStore = 0;

  let Inst{6-0} = opcode;
  let Inst{7} = imm_form;
}

// No operands: `ret`.
class FmtNone<bits<7> opcode, dag outs, dag ins, string mnemonic>
    : AlmInst<opcode, 0, outs, ins, mnemonic, ""> {
  let Inst{31-8} = 0;
}

// A source register: `push r0`.
class FmtA<bits<7> opcode, dag outs, dag ins, string mnemonic>
    : AlmInst<opcode, 0, outs, ins, mnemonic, "$a"> {
  bits<4> a;

  let Inst{11-8} = 0;
  let Inst{15-12} = a;
  let Inst{31-16} = 0;
}

// A destination register: `pop r0`.
class FmtB<bits<7> opcode, dag outs, dag ins, string mnemonic>
    : AlmInst<opcode, 0, outs, ins, mnemonic, "$b"> {
  bits<4> b;

  let Inst{11-8} = b;
  let Inst{31-12} = 0;
}

// A source register and a destination register: `add r0 r1`. The formats CB,
// AC, DB and AD of `asc.h` are this one with a control register or a register
// of the array in the place of A or B: `mov cr2 r0`, `mov r0 w0`.
class FmtAB<bits<7> opcode, dag outs, dag ins, string mnemonic>
    : AlmInst<opcode, 0, outs, ins, mnemonic, "$a $b"> {
  bits<4> a;
  bits<4> b;

  let Inst{11-8} = b;
  let Inst{15-12} = a;
  let Inst{31-16} = 0;
}

// An immediate value: `push 0x10`.
class FmtI<bits<7> opcode, dag outs, dag ins, string mnemonic>
    : AlmInst<opcode, 1, outs, ins, mnemonic, "$imm"> {
  bits<16> imm;

  let Inst{15-8} = 0;
  let Inst{31-16} = imm;
}

// An immediate value and a destination register: `add 0x10 r1`.
class FmtIB<bits<7> opcode, dag outs, dag ins, string mnemonic>
    : AlmInst<opcode, 1, outs, ins, mnemonic, "$imm $b"> {
  bits<4> b;
  bits<16> imm;

  let Inst{11-8} = b;
  let Inst{15-12} = 0;
  let Inst{31-16} = imm;
}

// A target relative to the instruction itself: `jmp label`. The immediate
// value counts instructions, not bytes.
class FmtRel<bits<7> opcode, dag outs, dag ins, string mnemonic>
    : AlmInst<opcode, 1, outs, ins, mnemonic, "$target"> {
  bits<16> target;

  let Inst{15-8} = 0;
  let Inst{31-16} = target;
}

// Memory at register A plus the immediate value, and a destination register:
// `lr 0x8(fp) r0`. The 20 bits of the memory operand are the number of its
// register and, below it, the displacement.
class FmtLoad<bits<7> opcode, dag outs, dag ins, string mnemonic>
    : AlmInst<opcode, 0, outs, ins, mnemonic, "$mem $b"> {
  bits<4> b;
  bits<20> mem;

  let Inst{11-8} = b;
  let Inst{15-12} = mem{19-16};
  let Inst{31-16} = mem{15-0};
}

// A source register, and memory at register B plus the immediate value:
// `sr r0 0x8(fp)`.
class FmtStore<bits<7> opcode, dag outs, dag ins, string mnemonic>
    : AlmInst<opcode, 0, outs, ins, mnemonic, "$a $mem"> {
  bits<4> a;
  bits<20> mem;

  let Inst{11-8} = mem{19-16};
  let Inst{15-12} = a;
  let Inst{31-16} = mem{15-0};
}

// Two source registers, and a destination register in the low 4 bits of the
// immediate value: `dot4 r0 r1 r2`.
class FmtABC<bits<7> opcode, dag outs, dag ins, string mnemonic>
    : AlmInst<opcode, 0, outs, ins, mnemonic, "$a $b $c"> {
  bits<4> a;
  bits<4> b;
  bits<4> c;

  let Inst{11-8} = b;
  let Inst{15-12} = a;
  let Inst{19-16} = c;
  let Inst{31-20} = 0;
}

// An instruction of the assembly language that the machine does not have.
// The assembler writes it as the instructions of its definition.
class AlmPseudo<dag outs, dag ins, string mnemonic, string operands>
    : Instruction {
  let Namespace = "Alm";
  let OutOperandList = outs;
  let InOperandList = ins;
  let AsmString = mnemonic#"\t"#operands;
  let isPseudo = 1;

  let hasSideEffects = 0;
  let mayLoad = 0;
  let mayStore = 0;
}
