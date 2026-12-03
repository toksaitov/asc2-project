; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; A `switch` with a jump table: the index is checked against the last case,
; times 4 is the offset of its entry, the address of the table is loaded with
; `li` and `lih`, and the jump goes through the entry.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

; CHECK-LABEL: table:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: cmp 4 r0
; CHECK-NEXT: ja [[DEFAULT:.LBB[0-9_]+]]
; CHECK-NEXT: # %bb.1:
; CHECK-NEXT: shl 2 r0
; CHECK-NEXT: li [[TABLE:.LJTI[0-9_]+]] r1
; CHECK-NEXT: add r0 r1
; CHECK-NEXT: lr 0(r1) r0
; CHECK-NEXT: jmp r0
; CHECK:      [[C0:.LBB[0-9_]+]]: # %c0
; CHECK-NEXT: li 10 r0
; CHECK:      [[DEFAULT]]: # %d
; CHECK-NEXT: li 0 r0
; CHECK:      [[TABLE]]:
; CHECK-NEXT: .long [[C0]]
; CHECK-NEXT: .long
; CHECK-NEXT: .long
; CHECK-NEXT: .long
; CHECK-NEXT: .long
; CHECK-NOT:  .long
define i32 @table(i32 %x) {
  switch i32 %x, label %d [
    i32 0, label %c0
    i32 1, label %c1
    i32 2, label %c2
    i32 3, label %c3
    i32 4, label %c4
  ]
c0:
  ret i32 10
c1:
  ret i32 11
c2:
  ret i32 12
c3:
  ret i32 13
c4:
  ret i32 14
d:
  ret i32 0
}

; A computed goto, `goto *tab[op]`: the address of a block is read from a
; table and jumped to through a register. The table holds the labels of the
; blocks, and `&&l` is the label loaded with `li`.
@tab = internal constant [3 x ptr] [ptr blockaddress(@dispatch, %a), ptr blockaddress(@dispatch, %b), ptr blockaddress(@dispatch, %c)]

; CHECK-LABEL: dispatch:
; CHECK:      li tab [[T:r[0-9]]]
; CHECK:      lr 0([[T]]) [[A:r[0-9]]]
; CHECK-NEXT: lr 12(fp) r0
; CHECK-NEXT: jmp [[A]]
; CHECK-NEXT: [[LA:.Ltmp[0-9]+]]:
; CHECK:      [[LC:.Ltmp[0-9]+]]:
; CHECK:      [[LB:.Ltmp[0-9]+]]:
define i32 @dispatch(i32 %op, i32 %x) {
entry:
  %p = getelementptr inbounds [3 x ptr], ptr @tab, i32 0, i32 %op
  %t = load ptr, ptr %p
  indirectbr ptr %t, [label %a, label %b, label %c]
a:
  %ra = add i32 %x, 1
  ret i32 %ra
b:
  %rb = mul i32 %x, 3
  ret i32 %rb
c:
  %rc = sub i32 %x, 5
  ret i32 %rc
}

; CHECK-LABEL: label_address:
; CHECK:      [[L:.Ltmp[0-9]+]]:
; CHECK:      li [[L]] r0
; CHECK-LABEL: tab:
; CHECK-NEXT: .long [[LA]]
; CHECK-NEXT: .long [[LB]]
; CHECK-NEXT: .long [[LC]]
define ptr @label_address() {
entry:
  br label %l
l:
  ret ptr blockaddress(@label_address, %l)
}
