; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; A function with arguments without names. They follow the named arguments
; on the stack, a word each and a value of 64 bits as two words with no
; alignment to 8 bytes. `va_start` points at the first of them, above the
; return address and the saved `fp`, and each `va_arg` reads one word and
; moves the pointer by 4.
;
; RUN: llc -mtriple=alm -O0 -verify-machineinstrs %s -o - | FileCheck %s --check-prefix=O0
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s --check-prefix=O2

; The named `n` is at 8(fp), so the first argument without a name is at
; 12(fp).
; O0-LABEL: sum:
; O0:      mov fp [[AP:r[0-9]]]
; O0-NEXT: add 12 [[AP]]
; O0-NEXT: sr [[AP]] -4(fp)
; O0-NEXT: lr -4(fp) [[P:r[0-9]]]
; O0-NEXT: mov [[P]] [[Q:r[0-9]]]
; O0-NEXT: add 4 [[Q]]
; O0-NEXT: sr [[Q]] -4(fp)
; O0-NEXT: lr 0([[P]]) [[P]]
; O2-LABEL: sum:
; O2-DAG:  lr 8(fp) r{{[0-9]}}
; O2-DAG:  lr 12(fp) r{{[0-9]}}
; O2-DAG:  lr 16(fp) r{{[0-9]}}
; O2:      ret
define i32 @sum(i32 %n, ...) {
  %ap = alloca ptr
  call void @llvm.va_start.p0(ptr %ap)
  %a = va_arg ptr %ap, i32
  %b = va_arg ptr %ap, i32
  call void @llvm.va_end.p0(ptr %ap)
  %s = add i32 %a, %b
  %r = add i32 %s, %n
  ret i32 %r
}

; A named value of 64 bits takes 8(fp) and 12(fp), so the arguments without
; names start at 16(fp): a value of 64 bits, the lower half first, and then
; a word right after it.
; O0-LABEL: wide:
; O0:      mov fp [[AP:r[0-9]]]
; O0-NEXT: add 16 [[AP]]
; O0-NEXT: sr [[AP]] -4(fp)
; O2-LABEL: wide:
; O2-DAG:  lr 16(fp) r0
; O2-DAG:  lr 20(fp) r1
; O2-DAG:  lr 24(fp) r{{[0-9]}}
; O2:      add r{{[0-9]}} r0
; O2-NEXT: adc r{{[0-9]}} r1
define i64 @wide(i64 %n, ...) {
  %ap = alloca ptr
  call void @llvm.va_start.p0(ptr %ap)
  %a = va_arg ptr %ap, i64
  %b = va_arg ptr %ap, i32
  call void @llvm.va_end.p0(ptr %ap)
  %b64 = sext i32 %b to i64
  %s = add i64 %a, %b64
  ret i64 %s
}

declare void @llvm.va_start.p0(ptr)
declare void @llvm.va_end.p0(ptr)
