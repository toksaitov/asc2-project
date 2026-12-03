//===- IntrinsicsAlm.td - Defines Alm intrinsics ------------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The intrinsics of Alm: the instructions of the dot-product unit, which C
// reaches through the builtins of clang's BuiltinsAlm.def.
//
//===----------------------------------------------------------------------===//

let TargetPrefix = "alm" in { // All intrinsics start with "llvm.alm.".

  // `dot4`: the first operand plus the four products of the signed bytes of
  // the other two. `ssat` and `usat` hold a value between -128 and 127 and
  // between 0 and 127. They depend on their operands alone.
  def int_alm_dot4 : DefaultAttrsIntrinsic<[llvm_i32_ty],
      [llvm_i32_ty, llvm_i32_ty, llvm_i32_ty], [IntrNoMem]>;
  def int_alm_ssat : DefaultAttrsIntrinsic<[llvm_i32_ty], [llvm_i32_ty],
      [IntrNoMem]>;
  def int_alm_usat : DefaultAttrsIntrinsic<[llvm_i32_ty], [llvm_i32_ty],
      [IntrNoMem]>;

  // The array keeps its weights and inputs between the instructions, so
  // each of the rest changes or reads a state that the optimizer must not
  // move past another. A register of the array is the constant number of
  // its encoding: 0-2 for `w0`-`w2` and 4-6 for `x0`-`x2`.
  def int_alm_array_set : Intrinsic<[], [llvm_i32_ty, llvm_i32_ty],
      [IntrNoMem, IntrHasSideEffects, ImmArg<ArgIndex<0>>]>;
  def int_alm_array_get : Intrinsic<[llvm_i32_ty], [llvm_i32_ty],
      [IntrNoMem, IntrHasSideEffects, ImmArg<ArgIndex<0>>]>;

  // `dotv` adds the dot product of the rows to its operand, and `dotm` adds
  // the dot product of each row to one of three.
  def int_alm_dotv : Intrinsic<[llvm_i32_ty], [llvm_i32_ty],
      [IntrNoMem, IntrHasSideEffects]>;
  def int_alm_dotm : Intrinsic<[llvm_i32_ty, llvm_i32_ty, llvm_i32_ty],
      [llvm_i32_ty, llvm_i32_ty, llvm_i32_ty],
      [IntrNoMem, IntrHasSideEffects]>;

  // `learn` changes the weights by the errors of the rows, and `xsh` shifts
  // a byte into the inputs.
  def int_alm_learn : Intrinsic<[], [llvm_i32_ty],
      [IntrNoMem, IntrHasSideEffects]>;
  def int_alm_xsh : Intrinsic<[], [llvm_i32_ty],
      [IntrNoMem, IntrHasSideEffects]>;
}
