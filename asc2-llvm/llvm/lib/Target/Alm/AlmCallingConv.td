//===-- AlmCallingConv.td - Alm calling convention ---------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The calling convention of Alm, the one of TinyCC in asc2-tcc: every argument
// goes onto the stack, and the result comes back in `r0` and `r1`.

// An argument takes whole words of 4 bytes, the first one at the lowest
// address. A value of 64 bits is two words, the lower half first, and is not
// aligned to 8 bytes. A structure passed by value is copied in place of an
// argument.
def CC_Alm : CallingConv<[
  CCIfByVal<CCPassByVal<4, 4>>,
  CCAssignToStack<4, 4>
]>;

// A result of 32 bits is in `r0`; the upper half of a result of 64 bits is in
// `r1`. A larger result is written to a place whose address the caller
// passes as a hidden first argument.
def RetCC_Alm : CallingConv<[
  CCIfType<[i32], CCAssignToReg<[R0, R1]>>
]>;

// A function gives these registers back as it got them. `r0`-`r3` and the
// flags are free. `lr` is not here: a `call` changes it, and the prologue
// saves it.
def CSR : CalleeSavedRegs<(add R4, R5, R6, R7, FP)>;
