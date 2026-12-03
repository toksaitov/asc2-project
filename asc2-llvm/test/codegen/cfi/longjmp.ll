; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; The call frame information of `__builtin_longjmp`. Its first load gives
; `fp` the value of the target's, so the CFA, fp+8 in the rest of the
; function, is reached from a copy of the function's own `fp`, made first.
; Once `sp` is the target's, the frame lies below it and the caller's
; registers are undefined: `lr`, `fp` and each register the function saved.
; The state of the function comes back after the jump when code of the
; function follows it. Without the information the code is the same.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck --check-prefix=NONE %s

; The buffer in r0, the target in r1 and the copy of fp in r2. The jump
; ends the function, and no rule follows it.
define void @last(ptr %buf) nounwind uwtable {
; CHECK-LABEL: last:
; CHECK:       .cfi_def_cfa_register fp
; CHECK-NEXT:  lr 8(fp) r0
; CHECK-NEXT:  mov fp r2
; CHECK-NEXT:  .cfi_remember_state
; CHECK-NEXT:  .cfi_def_cfa r2, 8
; CHECK-NEXT:  lr 0(r0) fp
; CHECK-NEXT:  lr 4(r0) r1
; CHECK-NEXT:  lr 8(r0) sp
; CHECK-NEXT:  .cfi_undefined lr
; CHECK-NEXT:  .cfi_undefined fp
; CHECK-NEXT:  jmp r1
; CHECK-NEXT:  .Lfunc_end
  call void @llvm.eh.sjlj.longjmp(ptr %buf)
  unreachable
}

; r4 and r5 saved by the prologue, and the return after the jump, under
; the rules of the body again. The buffer in r2 takes the copy to r1.
define i32 @middle(ptr %p, i32 %go) nounwind uwtable {
; CHECK-LABEL: middle:
; CHECK:       .cfi_offset r4, -12
; CHECK-NEXT:  .cfi_offset r5, -16
; CHECK:       mov fp r1
; CHECK-NEXT:  .cfi_remember_state
; CHECK-NEXT:  .cfi_def_cfa r1, 8
; CHECK-NEXT:  lr 0(r2) fp
; CHECK-NEXT:  lr 4(r2) r0
; CHECK-NEXT:  lr 8(r2) sp
; CHECK-NEXT:  .cfi_undefined lr
; CHECK-NEXT:  .cfi_undefined fp
; CHECK-NEXT:  .cfi_undefined r4
; CHECK-NEXT:  .cfi_undefined r5
; CHECK-NEXT:  jmp r0
; CHECK-NEXT:  .cfi_restore_state
; CHECK-NEXT:  .LBB
; CHECK:       .cfi_restore r4
; CHECK-NEXT:  .cfi_restore r5
; CHECK-NEXT:  mov fp sp
; CHECK-NEXT:  .cfi_def_cfa sp, 8
  call void asm sideeffect "li 0x14 r4", "~{r4},~{r5}"()
  %buf = call ptr asm sideeffect "mov $1 $0", "={r2},r"(ptr %p)
  %c = icmp ne i32 %go, 0
  br i1 %c, label %jump, label %back, !prof !0

jump:
  call void @llvm.eh.sjlj.longjmp(ptr %buf)
  unreachable

back:
  ret i32 1
}

; The same function with no unwind table: the same instructions, and no
; rule at all.
define i32 @plain(ptr %p, i32 %go) nounwind {
; NONE-LABEL: plain:
; NONE-NOT:    .cfi_
; NONE:        mov fp r1
; NONE-NEXT:   lr 0(r2) fp
; NONE-NEXT:   lr 4(r2) r0
; NONE-NEXT:   lr 8(r2) sp
; NONE-NEXT:   jmp r0
; NONE-NOT:    .cfi_
; NONE:        .Lfunc_end
  call void asm sideeffect "li 0x14 r4", "~{r4},~{r5}"()
  %buf = call ptr asm sideeffect "mov $1 $0", "={r2},r"(ptr %p)
  %c = icmp ne i32 %go, 0
  br i1 %c, label %jump, label %back, !prof !0

jump:
  call void @llvm.eh.sjlj.longjmp(ptr %buf)
  unreachable

back:
  ret i32 1
}

declare void @llvm.eh.sjlj.longjmp(ptr)

; The jump is the likely way, so the block of the jump comes before that of
; the return.
!0 = !{!"branch_weights", i32 100, i32 1}
