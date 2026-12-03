; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; `__builtin_return_address(0)` and `__builtin_frame_address(n)` read the
; frame chain of asc2-tcc/Readme.md: `fp` points to the saved `fp` of the
; caller, and the return address is the word above it.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

; CHECK-LABEL: return_address:
; CHECK:      mov sp fp
; CHECK-NEXT: lr 4(fp) r0
; CHECK-NEXT: mov fp sp
define ptr @return_address() {
  %r = call ptr @llvm.returnaddress(i32 0)
  ret ptr %r
}

; CHECK-LABEL: frame_address:
; CHECK:      mov sp fp
; CHECK-NEXT: mov fp r0
; CHECK-NEXT: mov fp sp
define ptr @frame_address() {
  %r = call ptr @llvm.frameaddress.p0(i32 0)
  ret ptr %r
}

; The frame of the caller is the saved `fp`.
; CHECK-LABEL: frame_address1:
; CHECK:      mov sp fp
; CHECK-NEXT: lr 0(fp) r0
; CHECK-NEXT: mov fp sp
define ptr @frame_address1() {
  %r = call ptr @llvm.frameaddress.p0(i32 1)
  ret ptr %r
}

; The return address of the caller is above the caller's frame.
; CHECK-LABEL: return_address1:
; CHECK:      mov sp fp
; CHECK-NEXT: lr 0(fp) r0
; CHECK-NEXT: lr 4(r0) r0
; CHECK-NEXT: mov fp sp
define ptr @return_address1() {
  %r = call ptr @llvm.returnaddress(i32 1)
  ret ptr %r
}

declare ptr @llvm.returnaddress(i32)
declare ptr @llvm.frameaddress.p0(i32)
