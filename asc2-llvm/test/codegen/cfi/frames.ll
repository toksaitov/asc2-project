; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; The call frame information of the Alm frame. The CFA is sp on entry, the
; caller's sp before `call`. `push lr` and `push fp` save the return address
; at CFA-4 and the caller's fp at CFA-8, and from `mov sp fp` on the CFA is
; fp+8, wherever sp goes: a large frame, an aligned frame and alloca move sp
; and leave the rule alone. A callee-saved register stored at fp-N is at
; CFA-(N+8). The epilogue undoes each step: the restores of the
; callee-saved registers after their loads, the CFA at sp+8 after `mov fp
; sp`, then sp+4 and sp+0 after the pops.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

declare void @use(ptr)
declare i32 @g(i32)

; A function with no locals keeps the frame chain.
define i32 @leaf(i32 %a, i32 %b) nounwind uwtable {
; CHECK-LABEL: leaf:
; CHECK:       .cfi_startproc
; CHECK:       push lr
; CHECK-NEXT:  .cfi_def_cfa_offset 4
; CHECK-NEXT:  .cfi_offset lr, -4
; CHECK-NEXT:  push fp
; CHECK-NEXT:  .cfi_def_cfa_offset 8
; CHECK-NEXT:  .cfi_offset fp, -8
; CHECK-NEXT:  mov sp fp
; CHECK-NEXT:  .cfi_def_cfa_register fp
; CHECK-NEXT:  lr 12(fp) r1
; CHECK-NEXT:  lr 8(fp) r0
; CHECK-NEXT:  add r1 r0
; CHECK-NEXT:  mov fp sp
; CHECK-NEXT:  .cfi_def_cfa sp, 8
; CHECK-NEXT:  pop fp
; CHECK-NEXT:  .cfi_def_cfa_offset 4
; CHECK-NEXT:  .cfi_restore fp
; CHECK-NEXT:  pop lr
; CHECK-NEXT:  .cfi_def_cfa_offset 0
; CHECK-NEXT:  .cfi_restore lr
; CHECK-NEXT:  ret
; CHECK:       .cfi_endproc
  %s = add i32 %a, %b
  ret i32 %s
}

; Three callee-saved registers at fp-4, fp-8 and fp-12.
define i32 @saves(i32 %a, i32 %b) nounwind uwtable {
; CHECK-LABEL: saves:
; CHECK:       .cfi_def_cfa_register fp
; CHECK-NEXT:  sub 16 sp
; CHECK-NEXT:  sr r4 -4(fp)
; CHECK-NEXT:  sr r5 -8(fp)
; CHECK-NEXT:  sr r6 -12(fp)
; CHECK-NEXT:  .cfi_offset r4, -12
; CHECK-NEXT:  .cfi_offset r5, -16
; CHECK-NEXT:  .cfi_offset r6, -20
; CHECK:       lr -12(fp) r6
; CHECK-NEXT:  lr -8(fp) r5
; CHECK-NEXT:  lr -4(fp) r4
; CHECK-NEXT:  .cfi_restore r4
; CHECK-NEXT:  .cfi_restore r5
; CHECK-NEXT:  .cfi_restore r6
; CHECK-NEXT:  mov fp sp
; CHECK-NEXT:  .cfi_def_cfa sp, 8
; CHECK:       .cfi_endproc
  %x = call i32 @g(i32 %a)
  %y = call i32 @g(i32 %b)
  %z = call i32 @g(i32 %x)
  %s = add i32 %x, %y
  %t = add i32 %s, %z
  %u = add i32 %t, %a
  ret i32 %u
}

; A frame too large for the immediate of `sub`: the rule stays fp+8.
define void @large() nounwind uwtable {
; CHECK-LABEL: large:
; CHECK:       mov sp fp
; CHECK-NEXT:  .cfi_def_cfa_register fp
; CHECK-NEXT:  li 70004 r3
; CHECK-NEXT:  sub r3 sp
; CHECK-NOT:   .cfi_
; CHECK:       mov fp sp
; CHECK-NEXT:  .cfi_def_cfa sp, 8
  %buf = alloca [70000 x i8], align 4
  call void @use(ptr %buf)
  ret void
}

; An aligned frame with alloca: `and` aligns sp and r7 is the base
; pointer, saved with r4 below fp.
define void @aligned(i32 %n) nounwind uwtable {
; CHECK-LABEL: aligned:
; CHECK:       .cfi_def_cfa_register fp
; CHECK-NEXT:  sub 24 sp
; CHECK-NEXT:  and -16 sp
; CHECK-NEXT:  sr r4 -4(fp)
; CHECK-NEXT:  sr r7 -8(fp)
; CHECK-NEXT:  .cfi_offset r4, -12
; CHECK-NEXT:  .cfi_offset r7, -16
; CHECK-NEXT:  mov sp r7
; CHECK-NOT:   .cfi_
; CHECK:       lr -8(fp) r7
; CHECK-NEXT:  lr -4(fp) r4
; CHECK-NEXT:  .cfi_restore r4
; CHECK-NEXT:  .cfi_restore r7
; CHECK-NEXT:  mov fp sp
; CHECK-NEXT:  .cfi_def_cfa sp, 8
  %buf = alloca [16 x i8], align 16
  %v = alloca i8, i32 %n, align 4
  call void @use(ptr %buf)
  call void @use(ptr %v)
  ret void
}
