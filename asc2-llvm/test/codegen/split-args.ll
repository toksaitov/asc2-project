; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; Arguments of more than one slot at -O0. Such an argument comes in parts,
; one per slot of 4 bytes: an element of a vector or a half of an `i64`. Its
; place on the stack is one fixed object over all its slots, and each part
; is loaded at its offset in it. At -O0 the local copy of an argument is
; dropped for the argument's own place when the sizes are equal, which holds
; for an `i64` and never for a vector of narrow elements, whose four bytes
; lie in four slots: the copy of a `<4 x i8>` is built from the parts.
;
; RUN: llc -mtriple=alm -O0 -verify-machineinstrs -stop-after=finalize-isel %s -o - | FileCheck %s

; CHECK-LABEL: name: f
; CHECK:      fixedStack:
; CHECK-NEXT: - { id: 0, type: default, offset: 0, size: 16, alignment: 4,
; CHECK:      stack:
; CHECK-NEXT: - { id: 0, name: v.addr, type: default, offset: 0, size: 4,
; CHECK:      [[E3:%[0-9]+]]:gpr = LRm %fixed-stack.0, 12
; CHECK-NEXT: [[E2:%[0-9]+]]:gpr = LRm %fixed-stack.0, 8
; CHECK-NEXT: [[E1:%[0-9]+]]:gpr = LRm %fixed-stack.0, 4
; CHECK-NEXT: [[E0:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: SRBm [[E3]], %stack.0.v.addr, 3
; CHECK-NEXT: SRBm [[E2]], %stack.0.v.addr, 2
; CHECK-NEXT: SRBm [[E1]], %stack.0.v.addr, 1
; CHECK-NEXT: SRBm [[E0]], %stack.0.v.addr, 0
; CHECK-NEXT: LRBUm %stack.0.v.addr, 1
define i32 @f(<4 x i8> %v) {
  %v.addr = alloca <4 x i8>, align 4
  store <4 x i8> %v, ptr %v.addr, align 4
  %x = load <4 x i8>, ptr %v.addr, align 4
  %e = extractelement <4 x i8> %x, i32 1
  %c = zext i8 %e to i32
  ret i32 %c
}

; A vector after another argument: its object begins at its first slot.
; CHECK-LABEL: name: g
; CHECK:      fixedStack:
; CHECK-NEXT: - { id: 0, type: default, offset: 4, size: 8, alignment: 4,
; CHECK:      - { id: 1, type: default, offset: 0, size: 4, alignment: 4,
; CHECK:      stack:
; CHECK-NEXT: - { id: 0, name: v.addr, type: default, offset: 0, size: 4,
; CHECK:      [[E1:%[0-9]+]]:gpr = LRm %fixed-stack.0, 4
; CHECK-NEXT: [[E0:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: [[A:%[0-9]+]]:gpr = LRm %fixed-stack.1, 0
; CHECK-NEXT: SRHm [[E1]], %stack.0.v.addr, 2
; CHECK-NEXT: SRHm [[E0]], %stack.0.v.addr, 0
; CHECK-NEXT: [[X:%[0-9]+]]:gpr = LRHm %stack.0.v.addr, 2
; CHECK-NEXT: ADDrr [[A]], killed [[X]]
define i32 @g(i32 %a, <2 x i16> %v) {
  %v.addr = alloca <2 x i16>, align 4
  store <2 x i16> %v, ptr %v.addr, align 4
  %x = load <2 x i16>, ptr %v.addr, align 4
  %e = extractelement <2 x i16> %x, i32 1
  %c = sext i16 %e to i32
  %r = add i32 %a, %c
  ret i32 %r
}

; The halves of an `i64` fill its two slots in the order of memory, so the
; argument's place serves as its copy, and the function may write it.
; CHECK-LABEL: name: h
; CHECK:      fixedStack:
; CHECK-NEXT: - { id: 0, type: default, offset: 8, size: 4, alignment: 4,
; CHECK:      - { id: 1, type: default, offset: 0, size: 8, alignment: 4,
; CHECK-NEXT: isImmutable: false, isAliased: true,
; CHECK:      stack: []
; CHECK:      LRm %fixed-stack.1, 4
; CHECK-NEXT: LRm %fixed-stack.1, 0
; CHECK-NEXT: [[B:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: [[X:%[0-9]+]]:gpr = LRm %fixed-stack.1, 0
; CHECK-NEXT: ADDrr [[X]], [[B]]
define i32 @h(i64 %a, i32 %b) {
  %a.addr = alloca i64, align 4
  store i64 %a, ptr %a.addr, align 4
  %x = load i64, ptr %a.addr, align 4
  %t = trunc i64 %x to i32
  %r = add i32 %t, %b
  ret i32 %r
}
