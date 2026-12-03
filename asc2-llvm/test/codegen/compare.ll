; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; Comparisons, conditional jumps and the choice between two values. `cmp a b`
; sets the flags by b - a, so `cmp r1 r0` with a in r0 and b in r1 compares
; a with b, and each of the ten conditions has its `set` instruction and its
; jump.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

; CHECK-LABEL: seteq:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: lr 12(fp) r1
; CHECK-NEXT: cmp r1 r0
; CHECK-NEXT: sete r0
define i32 @seteq(i32 %a, i32 %b) {
  %c = icmp eq i32 %a, %b
  %r = zext i1 %c to i32
  ret i32 %r
}

; CHECK-LABEL: setne:
; CHECK:      cmp r1 r0
; CHECK-NEXT: setne r0
define i32 @setne(i32 %a, i32 %b) {
  %c = icmp ne i32 %a, %b
  %r = zext i1 %c to i32
  ret i32 %r
}

; CHECK-LABEL: setlt:
; CHECK:      cmp r1 r0
; CHECK-NEXT: setl r0
define i32 @setlt(i32 %a, i32 %b) {
  %c = icmp slt i32 %a, %b
  %r = zext i1 %c to i32
  ret i32 %r
}

; CHECK-LABEL: setge:
; CHECK:      cmp r1 r0
; CHECK-NEXT: setge r0
define i32 @setge(i32 %a, i32 %b) {
  %c = icmp sge i32 %a, %b
  %r = zext i1 %c to i32
  ret i32 %r
}

; CHECK-LABEL: setle:
; CHECK:      cmp r1 r0
; CHECK-NEXT: setle r0
define i32 @setle(i32 %a, i32 %b) {
  %c = icmp sle i32 %a, %b
  %r = zext i1 %c to i32
  ret i32 %r
}

; CHECK-LABEL: setgt:
; CHECK:      cmp r1 r0
; CHECK-NEXT: setg r0
define i32 @setgt(i32 %a, i32 %b) {
  %c = icmp sgt i32 %a, %b
  %r = zext i1 %c to i32
  ret i32 %r
}

; CHECK-LABEL: setult:
; CHECK:      cmp r1 r0
; CHECK-NEXT: setb r0
define i32 @setult(i32 %a, i32 %b) {
  %c = icmp ult i32 %a, %b
  %r = zext i1 %c to i32
  ret i32 %r
}

; CHECK-LABEL: setuge:
; CHECK:      cmp r1 r0
; CHECK-NEXT: setae r0
define i32 @setuge(i32 %a, i32 %b) {
  %c = icmp uge i32 %a, %b
  %r = zext i1 %c to i32
  ret i32 %r
}

; CHECK-LABEL: setule:
; CHECK:      cmp r1 r0
; CHECK-NEXT: setbe r0
define i32 @setule(i32 %a, i32 %b) {
  %c = icmp ule i32 %a, %b
  %r = zext i1 %c to i32
  ret i32 %r
}

; CHECK-LABEL: setugt:
; CHECK:      cmp r1 r0
; CHECK-NEXT: seta r0
define i32 @setugt(i32 %a, i32 %b) {
  %c = icmp ugt i32 %a, %b
  %r = zext i1 %c to i32
  ret i32 %r
}

; A number of 16 bits is the first operand of `cmp` itself.
; CHECK-LABEL: setlt_imm:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: cmp 100 r0
; CHECK-NEXT: setl r0
define i32 @setlt_imm(i32 %a) {
  %c = icmp slt i32 %a, 100
  %r = zext i1 %c to i32
  ret i32 %r
}

; `if (a < b)` without a sign: the jump to the else part is its opposite,
; above or equal.
; CHECK-LABEL: branch:
; CHECK:      cmp r1 r0
; CHECK-NEXT: jae [[NO:.LBB[0-9_]+]]
; CHECK-NEXT: # %bb.1:
; CHECK-NEXT: li 1 r0
; CHECK:      [[NO]]:
; CHECK-NEXT: li 2 r0
define i32 @branch(i32 %a, i32 %b) {
  %c = icmp ult i32 %a, %b
  br i1 %c, label %yes, label %no
yes:
  ret i32 1
no:
  ret i32 2
}

; `a > b ? t + 1 : f + 2`: the machine has no choice instruction, so the
; selector writes a jump over a copy, and LLVM moves each sum into its arm.
; CHECK-LABEL: select:
; CHECK:      cmp r1 r0
; CHECK-NEXT: jg [[T:.LBB[0-9_]+]]
; CHECK-NEXT: # %bb.1:
; CHECK-NEXT: lr 20(fp) r0
; CHECK-NEXT: add 2 r0
; CHECK:      [[T]]:
; CHECK-NEXT: lr 16(fp) r0
; CHECK-NEXT: add 1 r0
define i32 @select(i32 %a, i32 %b, i32 %t, i32 %f) {
  %c = icmp sgt i32 %a, %b
  %t1 = add i32 %t, 1
  %f1 = add i32 %f, 2
  %r = select i1 %c, i32 %t1, i32 %f1
  ret i32 %r
}

; A vector, as the vectorizers of LLVM make at -O2, is taken apart into
; words. Each element is compared and chosen on its own.
; CHECK-LABEL: vector_select:
; CHECK:      lr 16(fp) r1
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: cmp r1 r0
; CHECK-NEXT: jl [[E0:.LBB[0-9_]+]]
; CHECK-NEXT: # %bb.1:
; CHECK-NEXT: mov r1 r0
; CHECK-NEXT: [[E0]]:
; CHECK-NEXT: lr 20(fp) r2
; CHECK-NEXT: lr 12(fp) r1
; CHECK-NEXT: cmp r2 r1
; CHECK-NEXT: jl [[E1:.LBB[0-9_]+]]
; CHECK-NEXT: # %bb.3:
; CHECK-NEXT: mov r2 r1
; CHECK-NEXT: [[E1]]:
define <2 x i32> @vector_select(<2 x i32> %a, <2 x i32> %b) {
  %c = icmp slt <2 x i32> %a, %b
  %r = select <2 x i1> %c, <2 x i32> %a, <2 x i32> %b
  ret <2 x i32> %r
}
