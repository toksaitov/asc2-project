; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; Addresses that the linker knows: of a global variable, of an element of
; one, of a function. Each is `li sym r`, which the assembler writes as `li`
; and `lih` side by side, one relocation pair that stays together for the
; flat format of Linux.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

@g = dso_local global i32 0
@a = dso_local global [10 x i32] zeroinitializer
@e = external global i32

; CHECK-LABEL: load_global:
; CHECK:      li g r0
; CHECK-NEXT: lr 0(r0) r0
define i32 @load_global() {
  %r = load i32, ptr @g
  ret i32 %r
}

; CHECK-LABEL: store_global:
; CHECK:      li g r0
; CHECK-NEXT: lr 8(fp) r1
; CHECK-NEXT: sr r1 0(r0)
define void @store_global(i32 %v) {
  store i32 %v, ptr @g
  ret void
}

; The offset of a[3] is part of the symbol's value.
; CHECK-LABEL: address_offset:
; CHECK:      li a+12 r0
; CHECK-NEXT: mov fp sp
define ptr @address_offset() {
  ret ptr getelementptr (i32, ptr @a, i32 3)
}

; A variable of another file, which may not be in this one's image either.
; CHECK-LABEL: load_external:
; CHECK:      li e r0
; CHECK-NEXT: lr 0(r0) r0
define i32 @load_external() {
  %r = load i32, ptr @e
  ret i32 %r
}

; CHECK-LABEL: function_address:
; CHECK:      li load_global r0
; CHECK-NEXT: mov fp sp
define ptr @function_address() {
  ret ptr @load_global
}
