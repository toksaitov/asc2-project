; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; Loads and stores of 8, 16 and 32 bits. A load of a byte or a half extends
; its sign (`lrb`, `lrh`) or fills with zeros (`lrbu`, `lrhu`); a store
; writes the low bytes of the register. The address is a register plus a
; displacement of 16 bits with a sign, and a larger one is added first.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

; CHECK-LABEL: load32:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: lr 8(r0) r0
define i32 @load32(ptr %p) {
  %q = getelementptr i32, ptr %p, i32 2
  %r = load i32, ptr %q
  ret i32 %r
}

; CHECK-LABEL: load16s:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: lrh 0(r0) r0
define i32 @load16s(ptr %p) {
  %v = load i16, ptr %p
  %r = sext i16 %v to i32
  ret i32 %r
}

; CHECK-LABEL: load16u:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: lrhu 0(r0) r0
define i32 @load16u(ptr %p) {
  %v = load i16, ptr %p
  %r = zext i16 %v to i32
  ret i32 %r
}

; CHECK-LABEL: load8s:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: lrb -1(r0) r0
define i32 @load8s(ptr %p) {
  %q = getelementptr i8, ptr %p, i32 -1
  %v = load i8, ptr %q
  %r = sext i8 %v to i32
  ret i32 %r
}

; CHECK-LABEL: load8u:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: lrbu 0(r0) r0
define i32 @load8u(ptr %p) {
  %v = load i8, ptr %p
  %r = zext i8 %v to i32
  ret i32 %r
}

; CHECK-LABEL: store32:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: lr 12(fp) r1
; CHECK-NEXT: sr r1 0(r0)
define void @store32(ptr %p, i32 %v) {
  store i32 %v, ptr %p
  ret void
}

; CHECK-LABEL: store16:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: lr 12(fp) r1
; CHECK-NEXT: srh r1 6(r0)
define void @store16(ptr %p, i32 %v) {
  %t = trunc i32 %v to i16
  %q = getelementptr i16, ptr %p, i32 3
  store i16 %t, ptr %q
  ret void
}

; CHECK-LABEL: store8:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: lr 12(fp) r1
; CHECK-NEXT: srb r1 0(r0)
define void @store8(ptr %p, i32 %v) {
  %t = trunc i32 %v to i8
  store i8 %t, ptr %p
  ret void
}

; 40000 is 0x00009C40: `li -25536` and `lih 0`.
; CHECK-LABEL: load_far:
; CHECK:      li -25536 r0
; CHECK-NEXT: lih 0 r0
; CHECK-NEXT: lr 8(fp) r1
; CHECK-NEXT: add r0 r1
; CHECK-NEXT: lr 0(r1) r0
define i32 @load_far(ptr %p) {
  %q = getelementptr i8, ptr %p, i32 40000
  %r = load i32, ptr %q
  ret i32 %r
}

; -32769 is 0xFFFF7FFF: `li 32767` and `lih 65535`.
; CHECK-LABEL: store_far:
; CHECK:      li 32767 r0
; CHECK-NEXT: lih 65535 r0
; CHECK-NEXT: lr 8(fp) r1
; CHECK-NEXT: add r0 r1
; CHECK-NEXT: lr 12(fp) r0
; CHECK-NEXT: sr r0 0(r1)
define void @store_far(ptr %p, i32 %v) {
  %q = getelementptr i8, ptr %p, i32 -32769
  store i32 %v, ptr %q
  ret void
}

; A local array whose lifetime is marked, as clang marks it at -O2. The
; marker names the slot by a frame index that is a target node already; the
; selector once made LEA of that node too, and selection stopped on an
; assertion. The array is at -16(fp): a[x & 3] = x, then a[1] + a[0].
; CHECK-LABEL: lifetime:
; CHECK:      sub 16 sp
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: mov r0 r1
; CHECK-NEXT: and 3 r1
; CHECK-NEXT: shl 2 r1
; CHECK-NEXT: mov fp r2
; CHECK-NEXT: add -16 r2
; CHECK-NEXT: add r1 r2
; CHECK-NEXT: sr r0 0(r2)
; CHECK-NEXT: lr -16(fp) r1
; CHECK-NEXT: lr -12(fp) r0
; CHECK-NEXT: add r1 r0
define i32 @lifetime(i32 %x) {
  %a = alloca [4 x i32], align 4
  call void @llvm.lifetime.start.p0(ptr %a)
  %i = and i32 %x, 3
  %p = getelementptr [4 x i32], ptr %a, i32 0, i32 %i
  store i32 %x, ptr %p
  %p1 = getelementptr [4 x i32], ptr %a, i32 0, i32 1
  %v1 = load i32, ptr %p1
  %v0 = load i32, ptr %a
  call void @llvm.lifetime.end.p0(ptr %a)
  %r = add i32 %v1, %v0
  ret i32 %r
}

declare void @llvm.lifetime.start.p0(ptr)
declare void @llvm.lifetime.end.p0(ptr)
