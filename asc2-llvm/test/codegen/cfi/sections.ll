; Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; Where the call frame information goes. C has no exceptions here, so the
; CFI is for the debugger alone and goes in .debug_frame, never .eh_frame:
; .eh_frame would need a 32-bit PC-relative relocation, which Alm does not
; have, and .debug_frame takes only R_ALM_32. A function with no unwind
; table and no debug information has no CFI.
;
; RUN: llc -mtriple=alm -O2 -verify-machineinstrs %s -o - | FileCheck %s --check-prefix=ASM
; RUN: llc -mtriple=alm -O2 -filetype=obj %s -o %t
; RUN: llvm-readelf -S %t | FileCheck %s --check-prefix=SECTIONS
; RUN: llvm-readelf -r %t | FileCheck %s --check-prefix=RELOCS
; RUN: llvm-dwarfdump --debug-frame %t | FileCheck %s --check-prefix=FRAME

declare i32 @g(i32)

; ASM:       .cfi_sections .debug_frame
; ASM-LABEL: unwound:
; ASM:       .cfi_startproc
; ASM:       .cfi_endproc
; ASM-LABEL: plain:
; ASM-NOT:   .cfi_
; ASM:       ret

; SECTIONS-NOT: .eh_frame
; SECTIONS:     .debug_frame
; SECTIONS-NOT: .eh_frame

; RELOCS:      Relocation section '.rela.debug_frame'
; RELOCS-NEXT: Offset
; RELOCS-NEXT: R_ALM_32 {{.*}} .debug_frame
; RELOCS-NEXT: R_ALM_32 {{.*}} .text
; RELOCS-NOT:  R_ALM

; The CIE: the return address in lr, DWARF 10, the CFA at sp, DWARF 9,
; and the rule of lr stated, so that the entry and the end of the epilogue,
; where `.cfi_restore lr` returns to it, need no default of the debugger.
; FRAME:      CIE
; FRAME:      Code alignment factor: 1
; FRAME-NEXT: Data alignment factor: -4
; FRAME-NEXT: Return address column: 10
; FRAME:      DW_CFA_def_cfa: SP +0
; FRAME-NEXT: DW_CFA_same_value: LR
; FRAME:      CFA=SP: LR=same
; FRAME:      FDE
; FRAME-NOT:  FDE

define i32 @unwound(i32 %a) nounwind uwtable {
  %r = call i32 @g(i32 %a)
  ret i32 %r
}

define i32 @plain(i32 %a) nounwind {
  %r = call i32 @g(i32 %a)
  ret i32 %r
}
