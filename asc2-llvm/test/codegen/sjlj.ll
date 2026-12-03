; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; `__builtin_setjmp` and `__builtin_longjmp`, as clang writes them: `fp` in
; the first word of the buffer and `sp` in the third, then the setjmp, which
; stores the address of its second return in the second word and gives 0.
; The longjmp keeps its own `fp` in a scratch register for the call frame
; information (cfi/longjmp.ll), loads `fp`, that address and `sp`, and
; jumps there, where the setjmp gives 1. The setjmp changes every register but `fp` and `sp`, so
; the function saves r4-r7, and it is marked as one that calls a function
; that returns twice. A function with a base register sets `r7` again at
; the second return: (fp - N) & -A, as its prologue does.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s
; RUN: llc -mtriple=alm -O2 -stop-after=finalize-isel %s -o - | FileCheck --check-prefix=MIR %s

; CHECK-LABEL: setjmp_arg:
; CHECK:      sr r4 -4(fp)
; CHECK-NEXT: sr r5 -8(fp)
; CHECK-NEXT: sr r6 -12(fp)
; CHECK-NEXT: sr r7 -16(fp)
; CHECK-NEXT: lr 8(fp) r0
; CHECK-NEXT: mov fp r1
; CHECK-NEXT: sr r1 0(r0)
; CHECK-NEXT: mov sp r1
; CHECK-NEXT: sr r1 8(r0)
; CHECK-NEXT: li [[RESUME:\.Ltmp[0-9]+]] r1
; CHECK-NEXT: sr r1 4(r0)
; CHECK-NEXT: li 0 r0
; CHECK-NEXT: jmp [[DONE:\.Ltmp[0-9]+]]
; CHECK-NEXT: [[RESUME]]:
; CHECK-NEXT: li 1 r0
; CHECK-NEXT: [[DONE]]:
; CHECK-NEXT: lr -16(fp) r7
; MIR-LABEL:  name: setjmp_arg
; MIR:        exposesReturnsTwice: true
; MIR:        EH_SJLJ_SETJMP %{{[0-9]+}}, implicit-def $r0, implicit-def dead $r1, implicit-def dead $r2, implicit-def dead $r3, implicit-def dead $r4, implicit-def dead $r5, implicit-def dead $r6, implicit-def dead $r7, implicit-def dead $lr, implicit-def dead $flags
define i32 @setjmp_arg(ptr %buf) {
  %fp = call ptr @llvm.frameaddress.p0(i32 0)
  store ptr %fp, ptr %buf
  %sp = call ptr @llvm.stacksave.p0()
  %slot = getelementptr inbounds ptr, ptr %buf, i32 2
  store ptr %sp, ptr %slot
  %r = call i32 @llvm.eh.sjlj.setjmp(ptr %buf)
  ret i32 %r
}

; The buffer in r0: the address goes through r1.
; CHECK-LABEL: setjmp_local:
; CHECK:      li [[RESUME:\.Ltmp[0-9]+]] r1
; CHECK-NEXT: sr r1 4(r0)
; CHECK-NEXT: li 0 r0
; CHECK-NEXT: jmp [[DONE:\.Ltmp[0-9]+]]
; CHECK-NEXT: [[RESUME]]:
; CHECK-NEXT: li 1 r0
; CHECK-NEXT: [[DONE]]:
define i32 @setjmp_local() {
  %buf = alloca [5 x ptr]
  %r = call i32 @llvm.eh.sjlj.setjmp(ptr %buf)
  call void @use(ptr %buf)
  ret i32 %r
}

; CHECK-LABEL: longjmp_r0:
; CHECK:      lr 8(fp) r0
; CHECK-NEXT: mov fp r2
; CHECK-NEXT: lr 0(r0) fp
; CHECK-NEXT: lr 4(r0) r1
; CHECK-NEXT: lr 8(r0) sp
; CHECK-NEXT: jmp r1
; CHECK-NEXT: .Lfunc_end
; MIR-LABEL:  name: longjmp_r0
; MIR:        exposesReturnsTwice: false
; MIR:        EH_SJLJ_LONGJMP
define void @longjmp_r0(ptr %buf) {
  call void @llvm.eh.sjlj.longjmp(ptr %buf)
  unreachable
}

; The buffer in r1: the address goes through r0, the copy of fp to r2.
; CHECK-LABEL: longjmp_r1:
; CHECK:      mov r0 r1
; CHECK-NEXT: #NO_APP
; CHECK-NEXT: mov fp r2
; CHECK-NEXT: lr 0(r1) fp
; CHECK-NEXT: lr 4(r1) r0
; CHECK-NEXT: lr 8(r1) sp
; CHECK-NEXT: jmp r0
define void @longjmp_r1(ptr %p) {
  %buf = call ptr asm sideeffect "mov $1 $0", "={r1},r"(ptr %p)
  call void @llvm.eh.sjlj.longjmp(ptr %buf)
  unreachable
}

; The buffer in r2: the address goes through r0, the copy of fp to r1.
; CHECK-LABEL: longjmp_r2:
; CHECK:      mov r0 r2
; CHECK-NEXT: #NO_APP
; CHECK-NEXT: mov fp r1
; CHECK-NEXT: lr 0(r2) fp
; CHECK-NEXT: lr 4(r2) r0
; CHECK-NEXT: lr 8(r2) sp
; CHECK-NEXT: jmp r0
define void @longjmp_r2(ptr %p) {
  %buf = call ptr asm sideeffect "mov $1 $0", "={r2},r"(ptr %p)
  call void @llvm.eh.sjlj.longjmp(ptr %buf)
  unreachable
}

; A local of 8 bytes and an object of variable size: the locals are reached
; from r7, which the second return sets again before it reads one.
; CHECK-LABEL: setjmp_base:
; CHECK:      sub [[N:[0-9]+]] sp
; CHECK-NEXT: and -8 sp
; CHECK:      mov sp r7
; CHECK:      jmp [[DONE:\.Ltmp[0-9]+]]
; CHECK-NEXT: .Ltmp{{[0-9]+}}:
; CHECK-NEXT: li -[[N]] r7
; CHECK-NEXT: add fp r7
; CHECK-NEXT: li -8 r0
; CHECK-NEXT: and r0 r7
; CHECK-NEXT: li 1 r0
; CHECK-NEXT: [[DONE]]:
; CHECK-NEXT: lr {{[0-9]+}}(r7)
define i32 @setjmp_base(i32 %n) {
  %wide = alloca i64, align 8
  %vla = alloca i32, i32 %n
  %buf = alloca [5 x ptr]
  store volatile i64 1, ptr %wide
  store volatile i32 2, ptr %vla
  %fp = call ptr @llvm.frameaddress.p0(i32 0)
  store ptr %fp, ptr %buf
  %sp = call ptr @llvm.stacksave.p0()
  %slot = getelementptr inbounds ptr, ptr %buf, i32 2
  store ptr %sp, ptr %slot
  %r = call i32 @llvm.eh.sjlj.setjmp(ptr %buf)
  %w = load volatile i64, ptr %wide
  %t = trunc i64 %w to i32
  %v = load volatile i32, ptr %vla
  %s = add i32 %t, %v
  %s2 = add i32 %s, %r
  ret i32 %s2
}

declare void @use(ptr)
declare ptr @llvm.frameaddress.p0(i32)
declare ptr @llvm.stacksave.p0()
declare i32 @llvm.eh.sjlj.setjmp(ptr)
declare void @llvm.eh.sjlj.longjmp(ptr)
