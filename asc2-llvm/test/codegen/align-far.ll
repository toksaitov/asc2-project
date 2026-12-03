; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; A local aligned to more than 32 KB is aligned by a mask wider than the 16
; bits of `and`: the prologue loads it into `r3`, as it does a wide amount
; for `sub`, and aligns `sp` with `and r3 sp`.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

declare void @use(ptr, ptr)

; CHECK-LABEL: align_far:
; CHECK:      li -65536 r3
; CHECK-NEXT: and r3 sp
; CHECK:      mov sp r7
define void @align_far(i32 %n) {
  %a = alloca i32, align 65536
  %v = alloca i32, i32 %n, align 4
  call void @use(ptr %a, ptr %v)
  ret void
}
