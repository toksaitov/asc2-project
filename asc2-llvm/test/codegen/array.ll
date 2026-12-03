; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; The intrinsics of the dot-product unit, which the builtins `__builtin_alm_*`
; of C call. `dot4`, `ssat`, `usat` and `popcnt` work on registers; the rest
; use the array, whose registers the allocator never takes. `dotm` reads and
; writes `r0`-`r2`, so its sums are copied there and back even when other
; values hold those registers across it.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s
; RUN: llc -mtriple=alm -O0 -verify-machineinstrs %s -o - | FileCheck %s --check-prefix=O0

; The sum is the last operand, and the result takes its place.
; CHECK-LABEL: dot4:
; CHECK:       lr 8(fp) [[ACC:r[0-7]]]
; CHECK:       dot4 r{{[0-7]}} r{{[0-7]}} [[ACC]]
; O0-LABEL:    dot4:
; O0:          lr 8(fp) [[ACC:r[0-7]]]
; O0:          dot4 r{{[0-7]}} r{{[0-7]}} [[ACC]]
define i32 @dot4(i32 %acc, i32 %a, i32 %b) {
  %r = call i32 @llvm.alm.dot4(i32 %acc, i32 %a, i32 %b)
  ret i32 %r
}

; CHECK-LABEL: sat:
; CHECK-DAG:   ssat r{{[0-7]}}
; CHECK-DAG:   usat r{{[0-7]}}
; CHECK-DAG:   popcnt r{{[0-7]}} r{{[0-7]}}
define i32 @sat(i32 %x, i32 %y, i32 %z) {
  %s = call i32 @llvm.alm.ssat(i32 %x)
  %u = call i32 @llvm.alm.usat(i32 %y)
  %p = call i32 @llvm.ctpop.i32(i32 %z)
  %a = add i32 %s, %u
  %r = add i32 %a, %p
  ret i32 %r
}

; Each register of the array by its number, written in order and read back.
; CHECK-LABEL: set_get:
; CHECK:       mov r{{[0-7]}} w0
; CHECK:       mov r{{[0-7]}} w1
; CHECK:       mov r{{[0-7]}} w2
; CHECK:       mov r{{[0-7]}} x0
; CHECK:       mov r{{[0-7]}} x1
; CHECK:       mov r{{[0-7]}} x2
; CHECK:       mov x2 r{{[0-7]}}
; CHECK:       mov w0 r{{[0-7]}}
; O0-LABEL:    set_get:
; O0:          mov r{{[0-7]}} w0
; O0:          mov x2 r{{[0-7]}}
define i32 @set_get(i32 %v) {
  call void @llvm.alm.array.set(i32 0, i32 %v)
  call void @llvm.alm.array.set(i32 1, i32 %v)
  call void @llvm.alm.array.set(i32 2, i32 %v)
  call void @llvm.alm.array.set(i32 4, i32 %v)
  call void @llvm.alm.array.set(i32 5, i32 %v)
  call void @llvm.alm.array.set(i32 6, i32 %v)
  %a = call i32 @llvm.alm.array.get(i32 6)
  %b = call i32 @llvm.alm.array.get(i32 0)
  %r = add i32 %a, %b
  ret i32 %r
}

; The array keeps its state between the calls, so neither the two `xsh` nor
; `learn` between them may go.
; CHECK-LABEL: dotv_learn_xsh:
; CHECK:       xsh r{{[0-7]}}
; CHECK-NEXT:  xsh r{{[0-7]}}
; CHECK:       learn r{{[0-7]}}
; CHECK:       dotv r{{[0-7]}}
define i32 @dotv_learn_xsh(i32 %b, i32 %e, i32 %acc) {
  call void @llvm.alm.xsh(i32 %b)
  call void @llvm.alm.xsh(i32 %b)
  call void @llvm.alm.learn(i32 %e)
  %r = call i32 @llvm.alm.dotv(i32 %acc)
  ret i32 %r
}

; The three sums come in `r1`-`r3` and leave through memory, so each moves
; to its place in `r0`-`r2` before `dotm` and out of it after.
; CHECK-LABEL: dotm:
; CHECK:       dotm r0
; CHECK-DAG:   sr r0 0(r{{[3-7]}})
; CHECK-DAG:   sr r1 4(r{{[3-7]}})
; CHECK-DAG:   sr r2 8(r{{[3-7]}})
; O0-LABEL:    dotm:
; O0:          dotm r0
define void @dotm(ptr %out, i32 %a, i32 %b, i32 %c) {
  %s = call { i32, i32, i32 } @llvm.alm.dotm(i32 %a, i32 %b, i32 %c)
  %s0 = extractvalue { i32, i32, i32 } %s, 0
  %s1 = extractvalue { i32, i32, i32 } %s, 1
  %s2 = extractvalue { i32, i32, i32 } %s, 2
  store i32 %s0, ptr %out
  %p1 = getelementptr i32, ptr %out, i32 1
  store i32 %s1, ptr %p1
  %p2 = getelementptr i32, ptr %out, i32 2
  store i32 %s2, ptr %p2
  ret void
}

; Eight values live across `dotm`, as many as there are registers, so some
; are stored before `dotm` and loaded after it. No value is loaded into
; `r0`-`r2` from the copy of the sums there to their stores.
; CHECK-LABEL: dotm_pressure:
; CHECK-DAG:   lr 8(fp) r0
; CHECK-DAG:   lr 12(fp) r1
; CHECK-DAG:   lr 16(fp) r2
; CHECK-NOT:   {{[[:space:]]r[0-2]([[:space:]]*#.*)?$}}
; CHECK:       dotm r0
; CHECK-NOT:   {{[[:space:]]r[0-2]([[:space:]]*#.*)?$}}
; CHECK:       lr -{{[0-9]+}}(fp) r{{[3-7]}} {{.*}}Folded Reload
; CHECK-NOT:   {{[[:space:]]r[0-2]([[:space:]]*#.*)?$}}
; CHECK-DAG:   sr r0 0(r{{[3-7]}})
; CHECK-DAG:   sr r1 4(r{{[3-7]}})
; CHECK-DAG:   sr r2 8(r{{[3-7]}})
; O0-LABEL:    dotm_pressure:
; O0:          dotm r0
; O0-NOT:      {{[[:space:]]r[12]([[:space:]]*#.*)?$}}
; O0:          sr r1 4(r0)
; O0-NEXT:     sr r2 8(r0)
@kept = global [8 x i32] zeroinitializer

define void @dotm_pressure(i32 %d, i32 %e, i32 %f, ptr %out) {
  %q1 = getelementptr i32, ptr @kept, i32 1
  %q2 = getelementptr i32, ptr @kept, i32 2
  %q3 = getelementptr i32, ptr @kept, i32 3
  %q4 = getelementptr i32, ptr @kept, i32 4
  %q5 = getelementptr i32, ptr @kept, i32 5
  %q6 = getelementptr i32, ptr @kept, i32 6
  %q7 = getelementptr i32, ptr @kept, i32 7
  %k0 = load volatile i32, ptr @kept
  %k1 = load volatile i32, ptr %q1
  %k2 = load volatile i32, ptr %q2
  %k3 = load volatile i32, ptr %q3
  %k4 = load volatile i32, ptr %q4
  %k5 = load volatile i32, ptr %q5
  %k6 = load volatile i32, ptr %q6
  %k7 = load volatile i32, ptr %q7
  %s = call { i32, i32, i32 } @llvm.alm.dotm(i32 %d, i32 %e, i32 %f)
  %s0 = extractvalue { i32, i32, i32 } %s, 0
  %s1 = extractvalue { i32, i32, i32 } %s, 1
  %s2 = extractvalue { i32, i32, i32 } %s, 2
  store volatile i32 %k0, ptr @kept
  store volatile i32 %k1, ptr %q1
  store volatile i32 %k2, ptr %q2
  store volatile i32 %k3, ptr %q3
  store volatile i32 %k4, ptr %q4
  store volatile i32 %k5, ptr %q5
  store volatile i32 %k6, ptr %q6
  store volatile i32 %k7, ptr %q7
  store i32 %s0, ptr %out
  %p1 = getelementptr i32, ptr %out, i32 1
  store i32 %s1, ptr %p1
  %p2 = getelementptr i32, ptr %out, i32 2
  store i32 %s2, ptr %p2
  ret void
}

declare i32 @llvm.alm.dot4(i32, i32, i32)
declare i32 @llvm.alm.ssat(i32)
declare i32 @llvm.alm.usat(i32)
declare i32 @llvm.ctpop.i32(i32)
declare void @llvm.alm.array.set(i32 immarg, i32)
declare i32 @llvm.alm.array.get(i32 immarg)
declare i32 @llvm.alm.dotv(i32)
declare { i32, i32, i32 } @llvm.alm.dotm(i32, i32, i32)
declare void @llvm.alm.learn(i32)
declare void @llvm.alm.xsh(i32)
