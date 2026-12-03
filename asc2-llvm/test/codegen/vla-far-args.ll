; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; In a function with an array of variable length, `sp` moves at each call
; by the size of the arguments on the stack. `r3` may hold an argument
; there, so an amount past the 16 bits of `sub` and `add` is taken in steps:
; 40000 bytes of a structure and the 4 of an `int` are 32764 and 7240.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

%struct.big = type { [10000 x i32] }

declare i32 @take(ptr byval(%struct.big) align 4, i32)

; CHECK-LABEL: vla_far_args:
; CHECK:      sub 32764 sp
; CHECK-NEXT: sub 7240 sp
; CHECK:      call take
; CHECK-NEXT: add 32764 sp
; CHECK-NEXT: add 7240 sp
define i32 @vla_far_args(i32 %n, ptr %p) {
  %v = alloca i32, i32 %n, align 4
  store i32 %n, ptr %v, align 4
  %x = load volatile i32, ptr %v, align 4
  %r = call i32 @take(ptr byval(%struct.big) align 4 %p, i32 %x)
  ret i32 %r
}
