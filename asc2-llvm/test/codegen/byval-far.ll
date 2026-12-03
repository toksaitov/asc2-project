; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; The loop that copies a large structure passed by value ends in `cmp` and
; `jne`, which stay one terminator until the frame is laid out. At -O0 the
; registers that live into the next turn are stored just before the
; terminators, and a slot more than 32 KB from fp is reached by an `add`,
; which sets the flags: the stores must come before `cmp`, not between
; `cmp` and `jne`. The crash of pr23135 of llvm-test-suite at -O0.
;
; RUN: llc -mtriple=alm -O0 -verify-machineinstrs %s -o - | FileCheck %s

%struct.big = type { [32768 x i32] }

declare i32 @sum(ptr byval(%struct.big) align 4, i32)

; CHECK-LABEL: pass_big:
; CHECK:      [[L:\.LBB[0-9_]+]]:
; CHECK:      lr 0({{r[0-7]}}) [[T:r[0-7]]]{{$}}
; CHECK-NEXT: sr [[T]] 0({{r[0-7]}}){{$}}
; CHECK:      sub 4 [[N:r[0-7]]]
; CHECK:      add fp
; CHECK-NEXT: sr {{.*}} Folded Spill
; CHECK:      cmp 0 [[N]]
; CHECK-NEXT: jne [[L]]
; CHECK:      call sum
define i32 @pass_big(i32 %n) {
  %v = alloca %struct.big, align 4
  %w = alloca %struct.big, align 4
  %r = call i32 @sum(ptr byval(%struct.big) align 4 %v, i32 %n)
  %s = call i32 @sum(ptr byval(%struct.big) align 4 %w, i32 %r)
  ret i32 %s
}
