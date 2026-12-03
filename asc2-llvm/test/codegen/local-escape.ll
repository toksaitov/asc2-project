; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; `llvm.localescape` names slots of the frame for `llvm.localrecover`, which
; adds each one's offset to `fp`. Its LOCAL_ESCAPE ends with the frame index
; and has no displacement after it: the count of the scavenger's slots
; (AlmFrameLowering::processFunctionBeforeFrameFinalized) passes over it,
; and the index becomes the offset from `fp`, a number with no register.
;
; RUN: llc -mtriple=alm -O0 -verify-machineinstrs %s -o - | FileCheck %s
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

; The escape is the last use of the slot.
; CHECK-LABEL: escape:
; CHECK:      .Lescape$frame_escape_0 = -4
; CHECK:      sr r0 -4(fp)
define i32 @escape() {
  %a = alloca i32
  store i32 7, ptr %a
  call void (...) @llvm.localescape(ptr %a)
  ret i32 0
}

; In a frame larger than a displacement reaches, the store to the array
; goes through a register, and each escape is still the offset alone. The
; scavenger's slot lies next to the saved `fp`, and `a` below it.
; CHECK-LABEL: escape_far:
; CHECK:      .Lescape_far$frame_escape_0 = -8
; CHECK-NEXT: .Lescape_far$frame_escape_1 = -40008
; CHECK-DAG:  sr r0 -8(fp)
; CHECK-DAG:  li -40008 r1
define i32 @escape_far() {
  %a = alloca i32
  %b = alloca [10000 x i32]
  store i32 7, ptr %a
  store i32 8, ptr %b
  call void (...) @llvm.localescape(ptr %a, ptr %b)
  ret i32 0
}

declare void @llvm.localescape(...)
