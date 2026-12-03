//===-- AlmRegisterInfo.td - Alm registers -----------------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The registers of Alm, with the names and the numbers of `asc.h`. A number is
// the four bits that name the register in an instruction word.

class AlmReg<bits<4> num, string name> : Register<name> {
  let Namespace = "Alm";
  let HWEncoding{3-0} = num;
}

// The registers that an instruction can name: `REG_ENC_TABLE` of `asc.h`. A
// debugger knows them by the same numbers.
class AlmCPUReg<bits<4> num, string name> : AlmReg<num, name>,
                                              DwarfRegNum<[num]>;

foreach i = 0...7 in
  def R#i : AlmCPUReg<i, "r"#i>;

def FP    : AlmCPUReg<8,  "fp">;
def SP    : AlmCPUReg<9,  "sp">;
def LR    : AlmCPUReg<10, "lr">;
def IP    : AlmCPUReg<11, "ip">;
def FLAGS : AlmCPUReg<12, "flags">;

// The control registers, which only the two privileged forms of `mov` name:
// `CTRL_REG_ENC_TABLE`. A debugger knows them by 16 plus the number, as the
// feature `org.asc2.alm.sys` of the debug interface does. That feature also
// has `ksp`, number 25, which no instruction names and so has no register
// here.
foreach i = 0...8 in
  def CR#i : AlmReg<i, "cr"#i>, DwarfRegNum<[!add(16, i)]>;

// The registers of the array of the dot products: the weights and the inputs
// of its rows, `DOT_REG_ENC_TABLE`. The array of Almurut II has three rows
// (`CPU_DOT_ROWS`), so the numbers 3 and 7, `w3` and `x3`, name no register.
// A debugger knows them by 32 plus the number: `org.asc2.alm.dot`.
foreach i = 0...2 in {
  def W#i : AlmReg<i, "w"#i>, DwarfRegNum<[!add(32, i)]>;
  def X#i : AlmReg<!add(4, i), "x"#i>, DwarfRegNum<[!add(36, i)]>;
}

// The registers that hold the values of a program, in the order in which the
// compiler takes them: `r0`-`r3`, which a call may change, then `r4`-`r7`,
// which it keeps, then the three that the calling convention gives a job.
def GPR : RegisterClass<"Alm", [i32], 32,
                        (add (sequence "R%u", 0, 7), FP, SP, LR)>;

// `flags` is written by the arithmetic instructions and read by the jumps.
// The compiler follows it from one to the other and never puts a value of
// the program in it.
def CCR : RegisterClass<"Alm", [i32], 32, (add FLAGS)> {
  let CopyCost = -1;
  let isAllocatable = 0;
}

// A register has its size from a class, so `ip` has a class of its own. An
// instruction names `ip` as it names a register of GPR: see `reg` in
// AlmInstrInfo.td.
def IPR : RegisterClass<"Alm", [i32], 32, (add IP)> {
  let isAllocatable = 0;
}

def CR : RegisterClass<"Alm", [i32], 32, (sequence "CR%u", 0, 8)> {
  let isAllocatable = 0;
}

def AR : RegisterClass<"Alm", [i32], 32,
                       (add (sequence "W%u", 0, 2), (sequence "X%u", 0, 2))> {
  let isAllocatable = 0;
}
