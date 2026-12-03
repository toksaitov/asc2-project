; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; Values of 64 bits, by expansion into halves of 32. A value is two registers
; or two words, the lower half first; a result is in r0 and r1. A sum adds
; the lower halves with `add`, which leaves the carry, and the upper halves
; with `adc`; a difference uses `sub` and `sbb`. A shift by a variable count,
; a product and a quotient of 64 bits are calls, in muldiv.ll.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

; CHECK-LABEL: add64:
; CHECK:      lr 16(fp) r2
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: lr 20(fp) r3
; CHECK-NEXT: lr 12(fp) r1
; CHECK-NEXT: add r2 r0
; CHECK-NEXT: adc r3 r1
define i64 @add64(i64 %a, i64 %b) {
  %r = add i64 %a, %b
  ret i64 %r
}

; CHECK-LABEL: sub64:
; CHECK:      lr 16(fp) r2
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: lr 20(fp) r3
; CHECK-NEXT: lr 12(fp) r1
; CHECK-NEXT: sub r2 r0
; CHECK-NEXT: sbb r3 r1
define i64 @sub64(i64 %a, i64 %b) {
  %r = sub i64 %a, %b
  ret i64 %r
}

; By 40: the upper half is the lower shifted by 8, and the lower is zero.
; CHECK-LABEL: shl64_const:
; CHECK:      lr 8(fp) r1
; CHECK-NEXT: shl 8 r1
; CHECK-NEXT: li 0 r0
define i64 @shl64_const(i64 %a) {
  %r = shl i64 %a, 40
  ret i64 %r
}

; By 4: the lower half takes the low 4 bits of the upper.
; CHECK-LABEL: lshr64_const:
; CHECK:      lr 12(fp) r1
; CHECK-NEXT: mov r1 r2
; CHECK-NEXT: shl 28 r2
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: shr 4 r0
; CHECK-NEXT: or r2 r0
; CHECK-NEXT: shr 4 r1
define i64 @lshr64_const(i64 %a) {
  %r = lshr i64 %a, 4
  ret i64 %r
}

; a < b with a sign: the lower halves compare without a sign, the upper
; halves with one, and the upper decide unless they are equal. The upper
; halves are compared a second time for the jump, since the comparison of
; the lower halves has changed the flags.
; CHECK-LABEL: cmp64:
; CHECK:      lr 12(fp) r2
; CHECK-NEXT: lr 20(fp) r3
; CHECK-NEXT: cmp r3 r2
; CHECK-NEXT: setl r1
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: lr 16(fp) r4
; CHECK-NEXT: cmp r4 r0
; CHECK-NEXT: setb r0
; CHECK-NEXT: cmp r3 r2
; CHECK-NEXT: je [[EQ:.LBB[0-9_]+]]
; CHECK-NEXT: # %bb.1:
; CHECK-NEXT: mov r1 r0
; CHECK-NEXT: [[EQ]]:
define i32 @cmp64(i64 %a, i64 %b) {
  %c = icmp slt i64 %a, %b
  %r = zext i1 %c to i32
  ret i32 %r
}
