/*
    Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
    See https://llvm.org/LICENSE.txt for license information.
    SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

    The layout of a firmware image, for `ld.lld -T firmware.ld`: the text in
    the boot ROM at 0x80800000, where the CPU starts, and the data in RAM at
    0x80001000, after the page of the interrupt vector table, with the
    variables that have no starting value right after it. It is the layout
    that TinyCC's linker makes with `-Ttext=0x80800000 -Tdata=0x80001000`,
    with its symbols `_etext`, `_edata` and `_end`, so `asc_elf2fw` turns
    the program into an image.

    `ld.lld` given only `-Ttext` and `-Tdata` places `.bss` after the
    section with the highest address, the text, and loads the ELF headers in
    a part of their own at 0x10000; a script with SECTIONS does neither.
*/

OUTPUT_FORMAT("elf32-alm")
ENTRY(_start)

SECTIONS
{
    .text 0x80800000 : { *(.text .text.*) }
    _etext = .;

    .data 0x80001000 : { *(.data .data.*) *(.rodata .rodata.*) }
    _edata = .;

    .bss : { *(.bss .bss.*) *(COMMON) }
    _end = .;
}
