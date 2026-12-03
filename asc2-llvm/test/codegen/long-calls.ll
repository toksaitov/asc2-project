; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; `-mlong-calls`, the feature `long-calls`: a call by name loads the address
; of the function with `li` and `lih` (LI32) and calls through the register,
; so that it reaches any address, as the kernel needs before ld.lld has its
; thunks. Without the feature the call is `call` with a distance.
;
; RUN: llc -mtriple=alm -mattr=+long-calls -O2 -verify-machineinstrs -stop-after=finalize-isel %s -o - | FileCheck %s
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs -stop-after=finalize-isel %s -o - | FileCheck --check-prefix=NEAR %s

declare i32 @callee(i32)

; CHECK-LABEL: name: far
; CHECK:      ADJCALLSTACKDOWN 4, 0
; CHECK:      [[F:%[0-9]+]]:gpr = LI32 @callee
; CHECK-NEXT: CALLr killed [[F]], csr, implicit-def dead $lr, implicit $sp, implicit-def $sp, implicit-def $r0
; CHECK-NEXT: ADJCALLSTACKUP 4, 0
; NEAR-LABEL: name: far
; NEAR:       CALLi @callee, csr
; NEAR-NOT:   LI32
define i32 @far(i32 %a) {
  %r = call i32 @callee(i32 %a)
  ret i32 %r
}

; A call of the runtime library is long too.
; CHECK-LABEL: name: divide
; CHECK:      [[F:%[0-9]+]]:gpr = LI32 &__divsi3
; CHECK-NEXT: CALLr killed [[F]], csr,
; NEAR-LABEL: name: divide
; NEAR:       CALLi &__divsi3, csr
define i32 @divide(i32 %a, i32 %b) {
  %r = sdiv i32 %a, %b
  ret i32 %r
}
