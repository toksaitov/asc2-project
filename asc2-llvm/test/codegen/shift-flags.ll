; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; A shift reads the flags for a count of 0, which leaves them as they are.
; No pattern reads the flags that a shift sets, so each shift of the
; selector has a dead def of FLAGS, and its read of them is undef: the
; flags before it need not be live (AlmISelLowering.cpp). The read of a
; live def would stay, but no input to llc makes one: InstrEmitter marks
; the def dead before the hook runs.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs -stop-after=finalize-isel %s -o - | FileCheck %s

; CHECK-LABEL: name: shl_rr
; CHECK:      SHLrr {{.*}}, implicit-def dead $flags, implicit undef $flags
define i32 @shl_rr(i32 %a, i32 %b) {
  %r = shl i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: name: shr_ri
; CHECK:      SHRri {{.*}}, 3, implicit-def dead $flags, implicit undef $flags
define i32 @shr_ri(i32 %a) {
  %r = lshr i32 %a, 3
  ret i32 %r
}

; CHECK-LABEL: name: sar_rr
; CHECK:      SARrr {{.*}}, implicit-def dead $flags, implicit undef $flags
define i32 @sar_rr(i32 %a, i32 %b) {
  %r = ashr i32 %a, %b
  ret i32 %r
}

; A test of the result is a compare of its own: the flags of the shift
; stay dead.
; CHECK-LABEL: name: shl_test
; CHECK:      SHLrr {{.*}}, implicit-def dead $flags, implicit undef $flags
; CHECK-NEXT: CMPri 0, {{.*}}, implicit-def $flags
; CHECK-NEXT: JNEi
define i32 @shl_test(i32 %a, i32 %b) {
  %r = shl i32 %a, %b
  %z = icmp eq i32 %r, 0
  br i1 %z, label %yes, label %no
yes:
  ret i32 1
no:
  ret i32 %r
}
