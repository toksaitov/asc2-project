; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; In a function that aligns its frame and has an object of variable size,
; `r7` holds the base of the locals (AlmFrameLowering::hasBP). Inline
; assembly that binds `r7` to an operand or clobbers it would move them, so
; llc refuses it. The other tests of inline assembly are in inline-asm.ll.
; The status of llc is checked on a line of its own, since in a pipe only
; the status of FileCheck counts: a diagnostic with status 0 fails.
;
; RUN: not llc -mtriple=alm -O2 %s -o /dev/null 2> %t
; RUN: FileCheck %s < %t

declare void @use(ptr, ptr)

; CHECK: error: inline assembly uses r7, the base of the locals
define i32 @operand(i32 %n) {
  %a = alloca i32, align 64
  %v = alloca i32, i32 %n, align 4
  call void @use(ptr %a, ptr %v)
  %r = call i32 asm sideeffect "int 0x80", "={r0},{r7}"(i32 %n)
  ret i32 %r
}

; CHECK: error: inline assembly uses r7, the base of the locals
define void @clobber(i32 %n) {
  %a = alloca i32, align 64
  %v = alloca i32, i32 %n, align 4
  call void asm sideeffect "li 0 r7", "~{r7}"()
  call void @use(ptr %a, ptr %v)
  ret void
}
