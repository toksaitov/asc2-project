; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; Arithmetic, logic and shifts of 32 bits. An instruction changes its second
; operand: `add r1 r0` adds r1 to r0. A right operand of 16 bits with a sign
; is the immediate form; a larger number is loaded with `li` and `lih`.
; The arguments are at 8(fp), 12(fp) and so on.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

; CHECK-LABEL: add_rr:
; CHECK:      lr 12(fp) r1
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: add r1 r0
define i32 @add_rr(i32 %a, i32 %b) {
  %r = add i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: add_min:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: add -32768 r0
define i32 @add_min(i32 %a) {
  %r = add i32 %a, -32768
  ret i32 %r
}

; CHECK-LABEL: add_max:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: add 32767 r0
define i32 @add_max(i32 %a) {
  %r = add i32 %a, 32767
  ret i32 %r
}

; 32768 does not fit: 0x00008000 is `li -32768` and `lih 0`.
; CHECK-LABEL: add_big:
; CHECK:      li -32768 r1
; CHECK-NEXT: lih 0 r1
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: add r1 r0
define i32 @add_big(i32 %a) {
  %r = add i32 %a, 32768
  ret i32 %r
}

; CHECK-LABEL: sub_rr:
; CHECK:      lr 12(fp) r1
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: sub r1 r0
define i32 @sub_rr(i32 %a, i32 %b) {
  %r = sub i32 %a, %b
  ret i32 %r
}

; LLVM subtracts a constant by adding its negative.
; CHECK-LABEL: sub_imm:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: add -7 r0
define i32 @sub_imm(i32 %a) {
  %r = sub i32 %a, 7
  ret i32 %r
}

; 0x12345678: the lower half 0x5678 and the upper half 0x1234.
; CHECK-LABEL: const_big:
; CHECK:      li 22136 r0
; CHECK-NEXT: lih 4660 r0
; CHECK-NEXT: mov fp sp
define i32 @const_big() {
  ret i32 305419896
}

; A negative number of 16 bits is one `li`, whose sign is extended.
; CHECK-LABEL: const_neg:
; CHECK:      li -1 r0
; CHECK-NEXT: mov fp sp
define i32 @const_neg() {
  ret i32 -1
}

; CHECK-LABEL: and_rr:
; CHECK:      and r1 r0
define i32 @and_rr(i32 %a, i32 %b) {
  %r = and i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: or_imm:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: or 255 r0
define i32 @or_imm(i32 %a) {
  %r = or i32 %a, 255
  ret i32 %r
}

; CHECK-LABEL: xor_rr:
; CHECK:      xor r1 r0
define i32 @xor_rr(i32 %a, i32 %b) {
  %r = xor i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: not_r:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: not r0
define i32 @not_r(i32 %a) {
  %r = xor i32 %a, -1
  ret i32 %r
}

; The sum keeps the value in a register, so that the mask is not a narrower
; load. 0xFFFF does not fit an immediate value; two shifts take the lower
; half.
; CHECK-LABEL: mask16:
; CHECK:      add r1 r0
; CHECK-NEXT: shl 16 r0
; CHECK-NEXT: shr 16 r0
define i32 @mask16(i32 %a, i32 %b) {
  %s = add i32 %a, %b
  %r = and i32 %s, 65535
  ret i32 %r
}

; CHECK-LABEL: zext8:
; CHECK:      add r1 r0
; CHECK-NEXT: and 255 r0
define i32 @zext8(i32 %a, i32 %b) {
  %s = add i32 %a, %b
  %r = and i32 %s, 255
  ret i32 %r
}

; The sign of a byte or a half in a register is extended by two shifts.
; CHECK-LABEL: sext8:
; CHECK:      add r1 r0
; CHECK-NEXT: shl 24 r0
; CHECK-NEXT: sar 24 r0
define i32 @sext8(i32 %a, i32 %b) {
  %s = add i32 %a, %b
  %t = trunc i32 %s to i8
  %r = sext i8 %t to i32
  ret i32 %r
}

; CHECK-LABEL: sext16:
; CHECK:      add r1 r0
; CHECK-NEXT: shl 16 r0
; CHECK-NEXT: sar 16 r0
define i32 @sext16(i32 %a, i32 %b) {
  %s = add i32 %a, %b
  %t = trunc i32 %s to i16
  %r = sext i16 %t to i32
  ret i32 %r
}

; CHECK-LABEL: shl_rr:
; CHECK:      lr 12(fp) r1
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: shl r1 r0
define i32 @shl_rr(i32 %a, i32 %b) {
  %r = shl i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: shr_imm:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: shr 3 r0
define i32 @shr_imm(i32 %a) {
  %r = lshr i32 %a, 3
  ret i32 %r
}

; CHECK-LABEL: sar_rr:
; CHECK:      lr 12(fp) r1
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: sar r1 r0
define i32 @sar_rr(i32 %a, i32 %b) {
  %r = ashr i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: popcount:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: popcnt r0 r0
define i32 @popcount(i32 %a) {
  %r = call i32 @llvm.ctpop.i32(i32 %a)
  ret i32 %r
}

declare i32 @llvm.ctpop.i32(i32)
