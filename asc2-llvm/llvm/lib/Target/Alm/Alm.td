//===-- Alm.td - Description of the Alm target -------------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The description of Alm that TableGen reads: the registers, the instructions
// with their encodings and their syntax, the calling convention and the
// patterns of the code generator. TableGen writes from it the tables of the
// encoder, of the printer and the parser of assembly, of the disassembler and
// of the instruction selector.

include "llvm/Target/Target.td"

include "AlmRegisterInfo.td"
include "AlmCallingConv.td"
include "AlmInstrInfo.td"
include "AlmPatterns.td"

// A pointer is in a general register in the pseudo-instructions that LLVM
// defines for every target.
defm : RemapAllTargetPseudoPointerOperands<GPR>;

// With `long-calls`, which clang sets for `-mlong-calls`, a call loads the
// address of the function into a register and goes through it, so the
// function may be anywhere in memory.
def FeatureLongCalls : SubtargetFeature<"long-calls", "UseLongCalls", "true",
                                        "Call every function through a register">;

def : ProcessorModel<"generic", NoSchedModel, []>;

def AlmInstrInfo : InstrInfo;

def AlmAsmParser : AsmParser;

def AlmInstPrinter : AsmWriter {
  string AsmWriterClassName = "InstPrinter";
}

def Alm : Target {
  let InstructionSet = AlmInstrInfo;
  let AssemblyParsers = [AlmAsmParser];
  let AssemblyWriters = [AlmInstPrinter];
}
