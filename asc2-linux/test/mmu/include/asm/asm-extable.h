/*
    The kernel's asm/asm-extable.h as `asa` takes it. `asa` has two sections,
    so an entry of the exception table goes into the data of the file. The
    build of the test puts a label before the first entry of the file and
    one after the last.
*/

#define _ASM_EXTABLE(insn, fixup) .section .data ; .long insn ; .long fixup ; .section .text
