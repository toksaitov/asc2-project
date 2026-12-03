; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; `memcpy` and `memset`. A small copy of a known size is loads and stores; a
; large one is a call of the function itself.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs -stop-after=finalize-isel %s -o - | FileCheck %s

; CHECK-LABEL: name: copy_small
; CHECK:      [[S:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: [[W1:%[0-9]+]]:gpr = LRm [[S]], 4
; CHECK-NEXT: [[D:%[0-9]+]]:gpr = LRm %fixed-stack.1, 0
; CHECK-NEXT: SRm killed [[W1]], [[D]], 4
; CHECK-NEXT: [[W0:%[0-9]+]]:gpr = LRm [[S]], 0
; CHECK-NEXT: SRm killed [[W0]], [[D]], 0
; CHECK-NEXT: RET
define void @copy_small(ptr %d, ptr %s) {
  call void @llvm.memcpy.p0.p0.i32(ptr align 4 %d, ptr align 4 %s, i32 8, i1 false)
  ret void
}

; memcpy(d, s, 400): d at sp, s at sp + 4, 400 at sp + 8.
; CHECK-LABEL: name: copy_large
; CHECK:      ADJCALLSTACKDOWN 12, 0
; CHECK-NEXT: [[N:%[0-9]+]]:gpr = LI 400
; CHECK-NEXT: [[SP:%[0-9]+]]:gpr = COPY $sp
; CHECK-NEXT: SRm killed [[N]], [[SP]], 8
; CHECK-NEXT: [[S:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: SRm killed [[S]], [[SP]], 4
; CHECK-NEXT: [[D:%[0-9]+]]:gpr = LRm %fixed-stack.1, 0
; CHECK-NEXT: SRm killed [[D]], [[SP]], 0
; CHECK-NEXT: CALLi &memcpy,
; CHECK-NEXT: ADJCALLSTACKUP 12, 0
define void @copy_large(ptr %d, ptr %s) {
  call void @llvm.memcpy.p0.p0.i32(ptr align 4 %d, ptr align 4 %s, i32 400, i1 false)
  ret void
}

; CHECK-LABEL: name: set_small
; CHECK:      [[D:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: [[Z:%[0-9]+]]:gpr = LI 0
; CHECK-NEXT: SRm [[Z]], [[D]], 4
; CHECK-NEXT: SRm [[Z]], [[D]], 0
; CHECK-NEXT: RET
define void @set_small(ptr %d) {
  call void @llvm.memset.p0.i32(ptr align 4 %d, i8 0, i32 8, i1 false)
  ret void
}

; memset(d, v, 400): the byte is passed as an int.
; CHECK-LABEL: name: set_large
; CHECK:      ADJCALLSTACKDOWN 12, 0
; CHECK:      SRm killed {{%[0-9]+}}, {{%[0-9]+}}, 8
; CHECK:      SRm killed {{%[0-9]+}}, {{%[0-9]+}}, 4
; CHECK:      SRm killed {{%[0-9]+}}, {{%[0-9]+}}, 0
; CHECK-NEXT: CALLi &memset,
; CHECK-NEXT: ADJCALLSTACKUP 12, 0
define void @set_large(ptr %d, i8 %v) {
  call void @llvm.memset.p0.i32(ptr align 4 %d, i8 %v, i32 400, i1 false)
  ret void
}

declare void @llvm.memcpy.p0.p0.i32(ptr, ptr, i32, i1)
declare void @llvm.memset.p0.i32(ptr, i8, i32, i1)
