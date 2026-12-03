; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; The calls of a function too long for a thunk of ld.lld, more than 120 KB
; (AlmLongCalls.cpp): each call by name loads the address into `r3` and
; calls through it. The hidden option `-alm-long-call-bytes` lowers the
; limit, so that a short function shows the long calls; under the limit
; of 120 KB the calls stay near. hunt/cases/longcall.c runs a function
; longer than it.
;
; RUN: llc -mtriple=alm -O0 -verify-machineinstrs -alm-long-call-bytes=8 %s -o - | FileCheck %s
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs -alm-long-call-bytes=8 %s -o - | FileCheck %s
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck --check-prefix=NEAR %s

declare i32 @callee(i32)

; CHECK-LABEL: short:
; CHECK:      li callee r3
; CHECK-NEXT: call r3
; CHECK:      li __divsi3 r3
; CHECK-NEXT: call r3
; NEAR-LABEL: short:
; NEAR:       call callee
; NEAR:       call __divsi3
define i32 @short(i32 %a) {
  %r = call i32 @callee(i32 %a)
  %q = sdiv i32 %r, %a
  ret i32 %q
}
