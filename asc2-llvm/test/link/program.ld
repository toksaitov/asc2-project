/*
    Under the Apache License v2.0 with LLVM Exceptions, as LLVM is.
    See https://llvm.org/LICENSE.txt for license information.
    SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

    The layout of a program of rach2, for `ld.lld -T program.ld`: the layout
    that TinyCC's linker makes by default. Two parts, as `LOAD` program
    headers: the first holds the ELF headers and the text at 0x400000, the
    second the data and the variables that have no starting value, from the
    next page on. The kernel loads only the `LOAD` parts, and the tests of
    rach2 change the fields of the first program header.

    `ld.lld` with no script starts at 0x10000, puts the read-only data in a
    part of its own and adds the program headers `PHDR` and `GNU_STACK`.
*/

OUTPUT_FORMAT("elf32-alm")
ENTRY(_start)

PHDRS
{
    text PT_LOAD FILEHDR PHDRS;
    data PT_LOAD;
}

SECTIONS
{
    . = 0x400000 + SIZEOF_HEADERS;
    .text : { *(.text .text.*) *(.rodata .rodata.*) } :text

    /* The next page, at the same offset in the page as in the file */
    . = ALIGN(0x1000) + (. & 0xfff);
    .data : { *(.data .data.*) } :data
    .bss : { *(.bss .bss.*) *(COMMON) } :data
}
