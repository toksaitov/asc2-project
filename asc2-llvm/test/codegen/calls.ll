; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; Calls by the calling convention of asc2-tcc: every argument on the stack,
; the first at the lowest address, a value of 64 bits as two words, the
; lower first and with no alignment to 8; the result in r0, its upper half
; in r1. ADJCALLSTACKDOWN takes the place of the arguments from the stack,
; each argument is stored at sp plus its offset, and ADJCALLSTACKUP gives the
; place back after the call.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs -stop-after=finalize-isel %s -o - | FileCheck %s

%struct.S = type { i32, i32, i32 }
%struct.E = type {}
%struct.Big = type { [100 x i32] }
%struct.Odd = type { [65 x i8] }

declare i32 @callee(i32, i32)
declare i64 @callee64(i64)
declare i32 @vararg(i32, ...)
declare void @byval(ptr byval(%struct.S) align 4)
declare void @big(ptr byval(%struct.Big) align 4)
declare void @odd(ptr byval(%struct.Odd) align 1)
declare void @sret(ptr sret(%struct.S) align 4)
declare void @take(ptr)

; CHECK-LABEL: name: direct
; CHECK:      ADJCALLSTACKDOWN 8, 0
; CHECK-NEXT: [[THREE:%[0-9]+]]:gpr = LI 3
; CHECK-NEXT: [[SP:%[0-9]+]]:gpr = COPY $sp
; CHECK-NEXT: SRm killed [[THREE]], [[SP]], 4
; CHECK-NEXT: [[A:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: SRm killed [[A]], [[SP]], 0
; CHECK-NEXT: CALLi @callee, csr, implicit-def dead $lr, implicit $sp, implicit-def $sp, implicit-def $r0
; CHECK-NEXT: ADJCALLSTACKUP 8, 0
; CHECK-NEXT: [[R:%[0-9]+]]:gpr = COPY $r0
; CHECK-NEXT: $r0 = COPY [[R]]
; CHECK-NEXT: RET implicit $r0
define i32 @direct(i32 %a) {
  %r = call i32 @callee(i32 %a, i32 3)
  ret i32 %r
}

; The pointer is the first argument, at the lowest address: fixed-stack.1.
; CHECK-LABEL: name: indirect
; CHECK:      ADJCALLSTACKDOWN 8, 0
; CHECK-NEXT: [[A:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: [[SP:%[0-9]+]]:gpr = COPY $sp
; CHECK-NEXT: SRm [[A]], [[SP]], 4
; CHECK-NEXT: SRm [[A]], [[SP]], 0
; CHECK-NEXT: [[F:%[0-9]+]]:gpr = LRm %fixed-stack.1, 0
; CHECK-NEXT: CALLr killed [[F]], csr,
; CHECK-NEXT: ADJCALLSTACKUP 8, 0
define i32 @indirect(ptr %f, i32 %a) {
  %r = call i32 %f(i32 %a, i32 %a)
  ret i32 %r
}

; The argument is one object of two slots, fixed-stack.0. Its lower half, at
; offset 0, goes to sp, the upper to sp + 4; the result comes back in r0 and
; r1.
; CHECK-LABEL: name: wide
; CHECK:      ADJCALLSTACKDOWN 8, 0
; CHECK-NEXT: [[HI:%[0-9]+]]:gpr = LRm %fixed-stack.0, 4
; CHECK-NEXT: [[SP:%[0-9]+]]:gpr = COPY $sp
; CHECK-NEXT: SRm killed [[HI]], [[SP]], 4
; CHECK-NEXT: [[LO:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: SRm killed [[LO]], [[SP]], 0
; CHECK-NEXT: CALLi @callee64, csr, implicit-def dead $lr, implicit $sp, implicit-def $sp, implicit-def $r0, implicit-def $r1
; CHECK-NEXT: ADJCALLSTACKUP 8, 0
; CHECK-NEXT: [[R0:%[0-9]+]]:gpr = COPY $r0
; CHECK-NEXT: [[R1:%[0-9]+]]:gpr = COPY $r1
; CHECK-NEXT: $r0 = COPY [[R0]]
; CHECK-NEXT: $r1 = COPY [[R1]]
; CHECK-NEXT: RET implicit $r0, implicit $r1
define i64 @wide(i64 %a) {
  %r = call i64 @callee64(i64 %a)
  ret i64 %r
}

; `vararg(1, 2LL, 3)`: the long long takes the words at 4 and 8, not 8 and
; 12, as TinyCC passes it.
; CHECK-LABEL: name: vcall
; CHECK:      ADJCALLSTACKDOWN 16, 0
; CHECK-NEXT: [[V3:%[0-9]+]]:gpr = LI 3
; CHECK-NEXT: [[SP:%[0-9]+]]:gpr = COPY $sp
; CHECK-NEXT: SRm killed [[V3]], [[SP]], 12
; CHECK-NEXT: [[HI:%[0-9]+]]:gpr = LI 0
; CHECK-NEXT: SRm killed [[HI]], [[SP]], 8
; CHECK-NEXT: [[LO:%[0-9]+]]:gpr = LI 2
; CHECK-NEXT: SRm killed [[LO]], [[SP]], 4
; CHECK-NEXT: [[V1:%[0-9]+]]:gpr = LI 1
; CHECK-NEXT: SRm killed [[V1]], [[SP]], 0
; CHECK-NEXT: CALLi @vararg,
; CHECK-NEXT: ADJCALLSTACKUP 16, 0
define i32 @vcall() {
  %r = call i32 (i32, ...) @vararg(i32 1, i64 2, i32 3)
  ret i32 %r
}

; A structure by value is copied into the place of the argument, word by
; word, with no call of memcpy.
; CHECK-LABEL: name: pass_byval
; CHECK:      ADJCALLSTACKDOWN 12, 0
; CHECK-NEXT: [[P:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: [[W2:%[0-9]+]]:gpr = LRm [[P]], 8
; CHECK-NEXT: [[SP:%[0-9]+]]:gpr = COPY $sp
; CHECK-NEXT: SRm killed [[W2]], [[SP]], 8
; CHECK-NEXT: [[W1:%[0-9]+]]:gpr = LRm [[P]], 4
; CHECK-NEXT: SRm killed [[W1]], [[SP]], 4
; CHECK-NEXT: [[W0:%[0-9]+]]:gpr = LRm [[P]], 0
; CHECK-NEXT: SRm killed [[W0]], [[SP]], 0
; CHECK-NEXT: CALLi @byval,
; CHECK-NEXT: ADJCALLSTACKUP 12, 0
define void @pass_byval(ptr %p) {
  call void @byval(ptr byval(%struct.S) align 4 %p)
  ret void
}

; A structure of more than 64 bytes is copied by a loop, a word at a time
; when the size and the alignment allow it, and the blocks of the loop lie
; inside the sequence of the call.
; CHECK-LABEL: name: pass_big
; CHECK:      ADJCALLSTACKDOWN 400, 0
; CHECK-NEXT: [[N:%[0-9]+]]:gpr = LI 400
; CHECK-NEXT: [[P:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: [[SP:%[0-9]+]]:gpr = COPY $sp
; CHECK:      bb.1 ({{.*}}call-frame-size 400):
; CHECK:      [[S:%[0-9]+]]:gpr = PHI [[P]], %bb.0, [[S2:%[0-9]+]], %bb.1
; CHECK-NEXT: [[D:%[0-9]+]]:gpr = PHI [[SP]], %bb.0, [[D2:%[0-9]+]], %bb.1
; CHECK-NEXT: [[I:%[0-9]+]]:gpr = PHI [[N]], %bb.0, [[I2:%[0-9]+]], %bb.1
; CHECK-NEXT: [[W:%[0-9]+]]:gpr = LRm [[S]], 0
; CHECK-NEXT: SRm [[W]], [[D]], 0
; CHECK-NEXT: [[S2]]:gpr = ADDri [[S]], 4,
; CHECK-NEXT: [[D2]]:gpr = ADDri [[D]], 4,
; CHECK-NEXT: [[I2]]:gpr = SUBri [[I]], 4,
; CHECK-NEXT: CMPJNE [[I2]], %bb.1,
; CHECK:      bb.2 ({{.*}}call-frame-size 400):
; CHECK-NEXT: CALLi @big,
; CHECK-NEXT: ADJCALLSTACKUP 400, 0
define void @pass_big(ptr %p) {
  call void @big(ptr byval(%struct.Big) align 4 %p)
  ret void
}

; A structure of 65 bytes is copied a byte at a time.
; CHECK-LABEL: name: pass_odd
; CHECK:      ADJCALLSTACKDOWN 68, 0
; CHECK:      LI 65
; CHECK:      LRBUm
; CHECK-NEXT: SRBm
; CHECK-NEXT: ADDri {{.*}}, 1,
; CHECK-NEXT: ADDri {{.*}}, 1,
; CHECK-NEXT: SUBri {{.*}}, 1,
; CHECK-NEXT: CMPJNE {{.*}}, %bb.1,
; CHECK:      CALLi @odd,
define void @pass_odd(ptr %p) {
  call void @odd(ptr byval(%struct.Odd) align 1 %p)
  ret void
}

; An empty structure by value, as GNU C has it, takes a slot of 4 bytes like
; any other argument, and the next argument follows that slot.
; CHECK-LABEL: name: take_empty
; CHECK:      fixedStack:
; CHECK:      offset: 4, size: 4
; CHECK:      offset: 0, size: 4
; CHECK:      [[B:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: $r0 = COPY [[B]]
define i32 @take_empty(ptr byval(%struct.E) align 4 %e, i32 %b) {
  ret i32 %b
}

; A structure returned in memory: its address is the hidden first argument.
; CHECK-LABEL: name: get_sret
; CHECK:      ADJCALLSTACKDOWN 4, 0
; CHECK-NEXT: [[P:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: [[SP:%[0-9]+]]:gpr = COPY $sp
; CHECK-NEXT: SRm killed [[P]], [[SP]], 0
; CHECK-NEXT: CALLi @sret,
; CHECK-NEXT: ADJCALLSTACKUP 4, 0
define void @get_sret(ptr %p) {
  call void @sret(ptr sret(%struct.S) align 4 %p)
  ret void
}

; A function that returns a structure of three words writes it through the
; hidden pointer, the first argument (fixed-stack.1), and returns nothing in
; r0, as TinyCC does.
; CHECK-LABEL: name: ret_struct
; CHECK:      [[P:%[0-9]+]]:gpr = LRm %fixed-stack.1, 0
; CHECK-NEXT: [[V3:%[0-9]+]]:gpr = LI 3
; CHECK-NEXT: SRm killed [[V3]], [[P]], 8
; CHECK-NEXT: [[V2:%[0-9]+]]:gpr = LI 2
; CHECK-NEXT: SRm killed [[V2]], [[P]], 4
; CHECK-NEXT: [[A:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: SRm killed [[A]], [[P]], 0
; CHECK-NEXT: RET{{$}}
define %struct.S @ret_struct(i32 %a) {
  %s0 = insertvalue %struct.S poison, i32 %a, 0
  %s1 = insertvalue %struct.S %s0, i32 2, 1
  %s2 = insertvalue %struct.S %s1, i32 3, 2
  ret %struct.S %s2
}

; The address of a local, `&x`, is the pseudo-instruction LEA of its slot.
; CHECK-LABEL: name: local_address
; CHECK:      [[X:%[0-9]+]]:gpr = LEA %stack.0.x, 0, implicit-def dead $flags
; CHECK:      SRm killed [[X]], {{%[0-9]+}}, 0
; CHECK:      CALLi @take,
define void @local_address() {
  %x = alloca i32
  store i32 5, ptr %x
  call void @take(ptr %x)
  ret void
}
