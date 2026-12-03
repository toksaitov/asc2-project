; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; A memory operand of inline assembly names a frame slot as a load or a
; store does: by a displacement from fp when the slot is within one, else
; by a register that holds its address.
;
; In `near` and `nearinc` the frame is a few words, and the assembly takes
; all eight general registers as inputs and has two memory operands: two
; locals, and `"+m"` on one, which is two operands of the same address.
; Each names fp, and no register is left over for an address.
;
; In `copy` and `inc` the frame is 128 KB, and every general register is
; live across the assembly. The register of a far slot is found by the
; scavenger after the allocator, which frees one through a slot next to fp
; when none is free. Two far operands of one instruction need two such
; registers at once, so the frame has a slot for each far address of its
; inline assembly.
;
; In `farinc` the frame is 128 KB and the assembly takes `r0`-`r6` as
; inputs and `"+m"` on the far local. Its two operands name one address,
; and both take `r7`, the only register left.
;
; In `args` and `field` the frame is a few words, but a structure of 32 KB
; is passed by value, and the assembly reaches two words above fp beyond
; the reach of a displacement: the arguments after the structure, and two
; fields at its end. Every general register is live across the assembly,
; so the scavenger frees two of them through two slots next to fp, which
; the frame has though it is small.
;
; In `moved` the assembly reaches four arguments after a structure of
; 32 KB and a local that the estimate of the frame puts within a
; displacement of fp. The four slots that the arguments need lie next to
; fp and move the local out of reach, so the assembly needs a fifth
; register, and the frame has a fifth slot.
;
; RUN: llc -mtriple=alm -O0 -verify-machineinstrs %s -o - | FileCheck %s
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s

%regs = type { i32, i32, i32, i32, i32, i32, i32, i32 }

; CHECK-LABEL: near:
; CHECK:      #APP
; CHECK-NEXT: sr r0 {{-[0-9]+}}(fp)
; CHECK-NEXT: sr r7 {{-[0-9]+}}(fp)
; CHECK-NEXT: #NO_APP
define void @near() {
  %x = alloca i32, align 4
  %y = alloca i32, align 4
  call void asm sideeffect "sr r0 $0\0Asr r7 $1", "=*m,=*m,{r0},{r1},{r2},{r3},{r4},{r5},{r6},{r7}"(ptr elementtype(i32) %x, ptr elementtype(i32) %y, i32 0, i32 1, i32 2, i32 3, i32 4, i32 5, i32 6, i32 7)
  ret void
}

; CHECK-LABEL: nearinc:
; CHECK:      #APP
; CHECK-NEXT: sr r0 [[X:-[0-9]+]](fp)
; CHECK-NEXT: sr r7 [[X]](fp)
; CHECK-NEXT: #NO_APP
define void @nearinc() {
  %x = alloca i32, align 4
  call void asm sideeffect "sr r0 $0\0Asr r7 $1", "=*m,*m,{r0},{r1},{r2},{r3},{r4},{r5},{r6},{r7}"(ptr elementtype(i32) %x, ptr elementtype(i32) %x, i32 0, i32 1, i32 2, i32 3, i32 4, i32 5, i32 6, i32 7)
  ret void
}

; CHECK-LABEL: copy:
; CHECK:      #APP
; CHECK:      #APP
; CHECK-NEXT: lr 0({{r[0-7]}}) [[T:r[0-7]]]
; CHECK-NEXT: sr [[T]] 0({{r[0-7]}})
; CHECK-NEXT: #NO_APP
define void @copy() {
  %x = alloca [16384 x i32], align 4
  %y = alloca [16384 x i32], align 4
  %v = call %regs asm sideeffect "", "={r0},={r1},={r2},={r3},={r4},={r5},={r6},={r7}"()
  %v0 = extractvalue %regs %v, 0
  %v1 = extractvalue %regs %v, 1
  %v2 = extractvalue %regs %v, 2
  %v3 = extractvalue %regs %v, 3
  %v4 = extractvalue %regs %v, 4
  %v5 = extractvalue %regs %v, 5
  %v6 = extractvalue %regs %v, 6
  %v7 = extractvalue %regs %v, 7
  %t = call i32 asm sideeffect "lr $2 $1\0Asr $1 $0", "=*m,=&r,*m"(ptr elementtype(i32) %y, ptr elementtype(i32) %x)
  call void asm sideeffect "", "{r0},{r1},{r2},{r3},{r4},{r5},{r6},{r7}"(i32 %v0, i32 %v1, i32 %v2, i32 %v3, i32 %v4, i32 %v5, i32 %v6, i32 %v7)
  ret void
}

; CHECK-LABEL: inc:
; CHECK:      #APP
; CHECK:      #APP
; CHECK-NEXT: lr 0([[X:r[0-7]]]) [[T:r[0-7]]]
; CHECK-NEXT: add 1 [[T]]
; CHECK-NEXT: sr [[T]] 0([[X]])
; CHECK-NEXT: #NO_APP
define void @inc() {
  %x = alloca [32768 x i32], align 4
  %v = call %regs asm sideeffect "", "={r0},={r1},={r2},={r3},={r4},={r5},={r6},={r7}"()
  %v0 = extractvalue %regs %v, 0
  %v1 = extractvalue %regs %v, 1
  %v2 = extractvalue %regs %v, 2
  %v3 = extractvalue %regs %v, 3
  %v4 = extractvalue %regs %v, 4
  %v5 = extractvalue %regs %v, 5
  %v6 = extractvalue %regs %v, 6
  %v7 = extractvalue %regs %v, 7
  %t = call i32 asm sideeffect "lr $0 $1\0Aadd 1 $1\0Asr $1 $0", "=*m,=&r,*m"(ptr elementtype(i32) %x, ptr elementtype(i32) %x)
  call void asm sideeffect "", "{r0},{r1},{r2},{r3},{r4},{r5},{r6},{r7}"(i32 %v0, i32 %v1, i32 %v2, i32 %v3, i32 %v4, i32 %v5, i32 %v6, i32 %v7)
  ret void
}

; CHECK-LABEL: farinc:
; CHECK:      add fp r7
; CHECK-NEXT: #APP
; CHECK-NEXT: sr r0 0(r7)
; CHECK-NEXT: sr r6 0(r7)
; CHECK-NEXT: #NO_APP
define void @farinc() {
  %x = alloca [32768 x i32], align 4
  call void asm sideeffect "sr r0 $0\0Asr r6 $1", "=*m,*m,{r0},{r1},{r2},{r3},{r4},{r5},{r6}"(ptr elementtype(i32) %x, ptr elementtype(i32) %x, i32 0, i32 1, i32 2, i32 3, i32 4, i32 5, i32 6)
  ret void
}

; CHECK-LABEL: args:
; CHECK:      #APP
; CHECK:      li 32780 [[B:r[0-7]]]
; CHECK-NEXT: add fp [[B]]
; CHECK:      li 32776 [[A:r[0-7]]]
; CHECK-NEXT: add fp [[A]]
; CHECK-NEXT: #APP
; CHECK-NEXT: lr 0([[A]]) [[T:r[0-7]]]
; CHECK-NEXT: sr [[T]] 0([[B]])
; CHECK-NEXT: #NO_APP
define void @args(ptr byval([8192 x i32]) align 4 %s, ptr byval(i32) align 4 %a, ptr byval(i32) align 4 %b) {
  %v = call %regs asm sideeffect "", "={r0},={r1},={r2},={r3},={r4},={r5},={r6},={r7}"()
  %v0 = extractvalue %regs %v, 0
  %v1 = extractvalue %regs %v, 1
  %v2 = extractvalue %regs %v, 2
  %v3 = extractvalue %regs %v, 3
  %v4 = extractvalue %regs %v, 4
  %v5 = extractvalue %regs %v, 5
  %v6 = extractvalue %regs %v, 6
  %v7 = extractvalue %regs %v, 7
  %t = call i32 asm sideeffect "lr $2 $1\0Asr $1 $0", "=*m,=&r,*m"(ptr elementtype(i32) %b, ptr elementtype(i32) %a)
  call void asm sideeffect "", "{r0},{r1},{r2},{r3},{r4},{r5},{r6},{r7}"(i32 %v0, i32 %v1, i32 %v2, i32 %v3, i32 %v4, i32 %v5, i32 %v6, i32 %v7)
  ret void
}

; CHECK-LABEL: field:
; CHECK:      #APP
; CHECK:      li 32772 [[Y:r[0-7]]]
; CHECK-NEXT: add fp [[Y]]
; CHECK:      li 32768 [[X:r[0-7]]]
; CHECK-NEXT: add fp [[X]]
; CHECK-NEXT: #APP
; CHECK-NEXT: lr 0([[X]]) [[T:r[0-7]]]
; CHECK-NEXT: sr [[T]] 0([[Y]])
; CHECK-NEXT: #NO_APP
define void @field(ptr byval([8192 x i32]) align 4 %s) {
  %y = getelementptr inbounds i8, ptr %s, i32 32764
  %x = getelementptr inbounds i8, ptr %s, i32 32760
  %v = call %regs asm sideeffect "", "={r0},={r1},={r2},={r3},={r4},={r5},={r6},={r7}"()
  %v0 = extractvalue %regs %v, 0
  %v1 = extractvalue %regs %v, 1
  %v2 = extractvalue %regs %v, 2
  %v3 = extractvalue %regs %v, 3
  %v4 = extractvalue %regs %v, 4
  %v5 = extractvalue %regs %v, 5
  %v6 = extractvalue %regs %v, 6
  %v7 = extractvalue %regs %v, 7
  %t = call i32 asm sideeffect "lr $2 $1\0Asr $1 $0", "=*m,=&r,*m"(ptr elementtype(i32) %y, ptr elementtype(i32) %x)
  call void asm sideeffect "", "{r0},{r1},{r2},{r3},{r4},{r5},{r6},{r7}"(i32 %v0, i32 %v1, i32 %v2, i32 %v3, i32 %v4, i32 %v5, i32 %v6, i32 %v7)
  ret void
}

; CHECK-LABEL: moved:
; CHECK:      #APP
; CHECK:      #APP
; CHECK-NEXT: # 0({{r[0-7]}}) 0({{r[0-7]}}) 0({{r[0-7]}}) 0({{r[0-7]}}) 0({{r[0-7]}})
; CHECK-NEXT: #NO_APP
define void @moved(ptr byval([8192 x i32]) align 4 %s, ptr byval(i32) align 4 %a, ptr byval(i32) align 4 %b, ptr byval(i32) align 4 %c, ptr byval(i32) align 4 %d) {
  %x = alloca [32740 x i8], align 4
  %v = call %regs asm sideeffect "", "={r0},={r1},={r2},={r3},={r4},={r5},={r6},={r7}"()
  %v0 = extractvalue %regs %v, 0
  %v1 = extractvalue %regs %v, 1
  %v2 = extractvalue %regs %v, 2
  %v3 = extractvalue %regs %v, 3
  %v4 = extractvalue %regs %v, 4
  %v5 = extractvalue %regs %v, 5
  %v6 = extractvalue %regs %v, 6
  %v7 = extractvalue %regs %v, 7
  call void asm sideeffect "# $0 $1 $2 $3 $4", "=*m,*m,*m,*m,*m"(ptr elementtype(i32) %x, ptr elementtype(i32) %a, ptr elementtype(i32) %b, ptr elementtype(i32) %c, ptr elementtype(i32) %d)
  call void asm sideeffect "", "{r0},{r1},{r2},{r3},{r4},{r5},{r6},{r7}"(i32 %v0, i32 %v1, i32 %v2, i32 %v3, i32 %v4, i32 %v5, i32 %v6, i32 %v7)
  ret void
}
