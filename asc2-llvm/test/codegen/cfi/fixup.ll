; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; A block laid out after an epilogue runs with the frame still set up, but
; the rows of .debug_frame follow the layout, and the epilogue has left the
; CFA at sp+0 with lr and fp restored. The pass cfi-fixup saves the rules at
; the end of the prologue with .cfi_remember_state and gives them back at
; the start of such a block with .cfi_restore_state. At -O0 each return
; keeps its own epilogue; at -O2 they merge, but a computed goto, as in
; asc2-tests/c/ops.c, can still put its block after the return.
;
; RUN: llc -mtriple=alm -O0 -verify-machineinstrs %s -o - | FileCheck %s

declare i32 @g(i32)

define i32 @early(i32 %a) nounwind uwtable {
; CHECK-LABEL: early:
; CHECK:       mov sp fp
; CHECK-NEXT:  .cfi_def_cfa_register fp
; CHECK-NEXT:  .cfi_remember_state
; CHECK-NEXT:  sub 8 sp
; CHECK:       .cfi_def_cfa_offset 0
; CHECK-NEXT:  .cfi_restore lr
; CHECK-NEXT:  ret
; CHECK-NEXT:  .LBB0_2:
; CHECK-NEXT:  .cfi_restore_state
; CHECK-NEXT:  lr -4(fp) r0
; CHECK:       call g
; CHECK:       .cfi_restore lr
; CHECK-NEXT:  ret
; CHECK-NEXT:  .Lfunc_end0:
entry:
  %c = icmp eq i32 %a, 0
  br i1 %c, label %done, label %more
done:
  ret i32 0
more:
  %r = call i32 @g(i32 %a)
  ret i32 %r
}
