; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; Atomics. Alm has no atomic instruction: each atomic operation is a call of
; `__atomic_*` in the runtime library, an operation the library lacks is a
; loop of `__atomic_compare_exchange_N`, and a fence emits no instruction.
; The `select` of `umax` in that loop sits between the start and the end of
; a call, which the verifier checks.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs -stop-after=finalize-isel %s -o - | FileCheck %s
; RUN: llc -mtriple=alm -O0 -verify-machineinstrs %s -o /dev/null

; CHECK-LABEL: name: rmw_add
; CHECK:      CALLi @__atomic_fetch_add_4,
; CHECK-NEXT: ADJCALLSTACKUP 12, 0
define i32 @rmw_add(ptr %p, i32 %v) {
  %r = atomicrmw add ptr %p, i32 %v seq_cst
  ret i32 %r
}

; CHECK-LABEL: name: rmw_umax
; CHECK:      CALLi @__atomic_load_4,
; CHECK:      bb.{{[0-9]+}}.atomicrmw.start (call-frame-size 20):
; CHECK:      CALLi @__atomic_compare_exchange_4,
; CHECK-NEXT: ADJCALLSTACKUP 20, 0
define i32 @rmw_umax(ptr %p, i32 %v) {
  %r = atomicrmw umax ptr %p, i32 %v seq_cst
  ret i32 %r
}

; CHECK-LABEL: name: cas
; CHECK:      CALLi @__atomic_compare_exchange_4,
; CHECK-NEXT: ADJCALLSTACKUP 20, 0
define i1 @cas(ptr %p, i32 %e, i32 %d) {
  %r = cmpxchg ptr %p, i32 %e, i32 %d seq_cst seq_cst
  %ok = extractvalue { i32, i1 } %r, 1
  ret i1 %ok
}

; CHECK-LABEL: name: load8
; CHECK:      CALLi @__atomic_load_1,
define i8 @load8(ptr %p) {
  %r = load atomic i8, ptr %p acquire, align 1
  ret i8 %r
}

; CHECK-LABEL: name: store64
; CHECK:      CALLi @__atomic_store_8,
define void @store64(ptr %p, i64 %v) {
  store atomic i64 %v, ptr %p release, align 8
  ret void
}

; CHECK-LABEL: name: xchg16
; CHECK:      CALLi @__atomic_exchange_2,
define i16 @xchg16(ptr %p, i16 %v) {
  %r = atomicrmw xchg ptr %p, i16 %v monotonic
  ret i16 %r
}

; CHECK-LABEL: name: fence
; CHECK:      bb.0
; CHECK-NEXT: MEMBARRIER
; CHECK-NEXT: RET
define void @fence() {
  fence seq_cst
  ret void
}
