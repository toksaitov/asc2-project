; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; Inline assembly with the constraints that the kernel uses: `r` for any
; general register, `i` and `n` for a number, `m` for memory, a register
; named in braces, as `register long x __asm__("r7")` gives it, and the
; clobbers `memory` and `cc`; and a naked function. An operand prints in the
; syntax of `asa`. inline-asm-r7.ll tests the use of `r7` where it holds the
; base of the locals.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs -stop-after=finalize-isel %s -o - | FileCheck --check-prefix=MIR %s

; CHECK-LABEL: reg:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: #APP
; CHECK-NEXT: add r0 r0
; CHECK-NEXT: #NO_APP
define i32 @reg(i32 %a) {
  %r = call i32 asm "add $1 $0", "=r,r,0"(i32 %a, i32 %a)
  ret i32 %r
}

; CHECK-LABEL: imm:
; CHECK:      #APP
; CHECK-NEXT: int 3
; CHECK-NEXT: #NO_APP
; CHECK-NEXT: #APP
; CHECK-NEXT: push -5
; CHECK-NEXT: #NO_APP
define void @imm() {
  call void asm sideeffect "int $0", "i"(i32 3)
  call void asm sideeffect "push $0", "n"(i32 -5)
  ret void
}

; CHECK-LABEL: mem:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: #APP
; CHECK-NEXT: lr 4(r0) r0
; CHECK-NEXT: #NO_APP
define i32 @mem(ptr %p) {
  %q = getelementptr i32, ptr %p, i32 1
  %r = call i32 asm "lr $1 $0", "=r,*m"(ptr elementtype(i32) %q)
  ret i32 %r
}

; A system call of nolibc: the number in r7, an argument in r1, the result
; in r0. r7 is kept for the caller, so the function saves it.
; CHECK-LABEL: bound:
; CHECK:      sr r7 -4(fp)
; CHECK-NEXT: lr 8(fp) r7
; CHECK-NEXT: li 9 r1
; CHECK-NEXT: #APP
; CHECK-NEXT: int 128
; CHECK-NEXT: #NO_APP
; CHECK-NEXT: lr -4(fp) r7
; MIR-LABEL: name: bound
; MIR:       INLINEASM &"int 0x80", sideeffect mayload maystore attdialect, regdef, implicit-def $r0, reguse, $r7, reguse, $r1, clobber, implicit-def early-clobber $flags
define i32 @bound(i32 %a) {
  %r = call i32 asm sideeffect "int 0x80", "={r0},{r7},{r1},~{memory},~{cc}"(i32 %a, i32 9)
  ret i32 %r
}

; The system call of nolibc with the most arguments: six of them in r0 to
; r5 and the number in r7, all registers but r6 bound at once. r4, r5 and
; r7 are kept for the caller, so the function saves them.
; CHECK-LABEL: syscall6:
; CHECK-DAG:  sr r4 {{-[0-9]+}}(fp)
; CHECK-DAG:  sr r5 {{-[0-9]+}}(fp)
; CHECK-DAG:  sr r7 {{-[0-9]+}}(fp)
; CHECK-DAG:  lr 8(fp) r0
; CHECK-DAG:  lr 12(fp) r1
; CHECK-DAG:  lr 16(fp) r2
; CHECK-DAG:  lr 20(fp) r3
; CHECK-DAG:  lr 24(fp) r4
; CHECK-DAG:  lr 28(fp) r5
; CHECK-DAG:  li 222 r7
; CHECK:      #APP
; CHECK-NEXT: int 128
; CHECK-NEXT: #NO_APP
define i32 @syscall6(i32 %a, i32 %b, i32 %c, i32 %d, i32 %e, i32 %f) {
  %r = call i32 asm sideeffect "int 0x80", "={r0},{r0},{r1},{r2},{r3},{r4},{r5},{r7},~{memory},~{cc}"(i32 %a, i32 %b, i32 %c, i32 %d, i32 %e, i32 %f, i32 222)
  ret i32 %r
}

; A naked function, as `_start` of nolibc: the assembly alone, with no
; prologue and no epilogue.
; CHECK-LABEL: naked:
; CHECK-NEXT: # %bb.0:
; CHECK-NEXT: #APP
; CHECK-NEXT: mov r0 sp
; CHECK-NEXT: hlt
; CHECK-NEXT: #NO_APP
; CHECK-NEXT: .Lfunc_end{{[0-9]+}}:
define void @naked() naked {
  call void asm sideeffect "mov r0 sp\0Ahlt", ""()
  unreachable
}

; The clobber `cc` is the register `flags`: LLVM would drop a name it does
; not know.
; MIR-LABEL: name: clobber_cc
; MIR:       INLINEASM &nop, sideeffect attdialect, clobber, implicit-def early-clobber $flags
define void @clobber_cc() {
  call void asm sideeffect "nop", "~{cc}"()
  ret void
}
