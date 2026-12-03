; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; Multiplication and division. `mul` gives the lower 32 bits of a product;
; the machine does not divide, so a quotient and a remainder are calls of
; the runtime library with the names of compiler-rt, and so is the upper
; half of a product.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs -stop-after=finalize-isel %s -o - | FileCheck %s

; CHECK-LABEL: name: mul_rr
; CHECK:      MULrr
define i32 @mul_rr(i32 %a, i32 %b) {
  %r = mul i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: name: mul_imm
; CHECK:      MULri {{.*}}, 100
define i32 @mul_imm(i32 %a) {
  %r = mul i32 %a, 100
  ret i32 %r
}

; CHECK-LABEL: name: sdiv
; CHECK:      ADJCALLSTACKDOWN 8, 0
; CHECK:      CALLi &__divsi3, csr, implicit-def dead $lr, implicit $sp, implicit-def $sp, implicit-def $r0
; CHECK-NEXT: ADJCALLSTACKUP 8, 0
define i32 @sdiv(i32 %a, i32 %b) {
  %r = sdiv i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: name: udiv
; CHECK:      CALLi &__udivsi3,
define i32 @udiv(i32 %a, i32 %b) {
  %r = udiv i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: name: srem
; CHECK:      CALLi &__modsi3,
define i32 @srem(i32 %a, i32 %b) {
  %r = srem i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: name: urem
; CHECK:      CALLi &__umodsi3,
define i32 @urem(i32 %a, i32 %b) {
  %r = urem i32 %a, %b
  ret i32 %r
}

; The upper half of a product with a sign: both values are extended to 64
; bits, a first at the lowest address, and the result's upper half, r1, is
; the value.
; CHECK-LABEL: name: mulhs
; CHECK:      [[B:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT: [[BS:%[0-9]+]]:gpr = SARri [[B]], 31
; CHECK-NEXT: {{%[0-9]+}}:gpr = COPY $sp
; CHECK-NEXT: SRm killed [[BS]], {{%[0-9]+}}, 12
; CHECK-NEXT: SRm [[B]], {{%[0-9]+}}, 8
; CHECK-NEXT: [[A:%[0-9]+]]:gpr = LRm %fixed-stack.1, 0
; CHECK-NEXT: [[AS:%[0-9]+]]:gpr = SARri [[A]], 31
; CHECK-NEXT: SRm killed [[AS]], {{%[0-9]+}}, 4
; CHECK-NEXT: SRm [[A]], {{%[0-9]+}}, 0
; CHECK-NEXT: CALLi &__muldi3,
; CHECK-NEXT: ADJCALLSTACKUP 16, 0
; CHECK-NEXT: {{%[0-9]+}}:gpr = COPY $r0
; CHECK-NEXT: [[HI:%[0-9]+]]:gpr = COPY $r1
; CHECK-NEXT: $r0 = COPY [[HI]]
define i32 @mulhs(i32 %a, i32 %b) {
  %x = sext i32 %a to i64
  %y = sext i32 %b to i64
  %p = mul i64 %x, %y
  %h = lshr i64 %p, 32
  %r = trunc i64 %h to i32
  ret i32 %r
}

; A shift of 64 bits by a variable count, and a product and a quotient of
; 64 bits.

; __ashldi3(a, n): the two halves of a, then the count as an int. Each
; `i64` argument is one object of two slots: n is fixed-stack.0, a is
; fixed-stack.1.
; CHECK-LABEL: name: shl64_var
; CHECK:       ADJCALLSTACKDOWN 12, 0
; CHECK:       [[N:%[0-9]+]]:gpr = LRm %fixed-stack.0, 0
; CHECK-NEXT:  {{%[0-9]+}}:gpr = COPY $sp
; CHECK-NEXT:  SRm killed [[N]], {{%[0-9]+}}, 8
; CHECK-NEXT:  [[HI:%[0-9]+]]:gpr = LRm %fixed-stack.1, 4
; CHECK-NEXT:  SRm killed [[HI]], {{%[0-9]+}}, 4
; CHECK-NEXT:  [[LO:%[0-9]+]]:gpr = LRm %fixed-stack.1, 0
; CHECK-NEXT:  SRm killed [[LO]], {{%[0-9]+}}, 0
; CHECK:       CALLi &__ashldi3, csr, implicit-def dead $lr, implicit $sp, implicit-def $sp, implicit-def $r0, implicit-def $r1
; CHECK-NEXT:  ADJCALLSTACKUP 12, 0
define i64 @shl64_var(i64 %a, i64 %n) {
  %r = shl i64 %a, %n
  ret i64 %r
}

; CHECK-LABEL: name: mul64
; CHECK:       ADJCALLSTACKDOWN 16, 0
; CHECK:       CALLi &__muldi3,
; CHECK-NEXT:  ADJCALLSTACKUP 16, 0
define i64 @mul64(i64 %a, i64 %b) {
  %r = mul i64 %a, %b
  ret i64 %r
}

; CHECK-LABEL: name: sdiv64
; CHECK:       CALLi &__divdi3,
define i64 @sdiv64(i64 %a, i64 %b) {
  %r = sdiv i64 %a, %b
  ret i64 %r
}

; The division of a vector by a constant vector, as clang made at -O2 from
; varargs.c of the C suite. Before the vector is taken apart, the division
; by a constant asks for the type of a comparison of vectors: without that
; type llc stopped here. Each element is one call.
; CHECK-LABEL: name: vector_udiv
; CHECK:       CALLi &__udivsi3,
; CHECK:       CALLi &__udivsi3,
; CHECK:       $r0 = COPY
; CHECK-NEXT:  $r1 = COPY
; CHECK-NEXT:  RET implicit $r0, implicit $r1
define <2 x i32> @vector_udiv(<2 x i32> %a) {
  %r = udiv <2 x i32> %a, <i32 1000000, i32 100000>
  ret <2 x i32> %r
}
