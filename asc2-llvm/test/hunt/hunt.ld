/*
    The layout of a program of the hunt, for `ld.lld -T hunt.ld`: start.o
    alone in the boot ROM at 0x80800000, and the text of the rest of the
    program with its data in RAM at 0x80001000, so that a program of more
    than the 256 KB of the boot ROM runs on the emulator with 8 MB of RAM,
    `asc_reftrace_8m`. The variables that have no starting value come right
    after the data, from `_edata` to `_end`, both aligned to a word. The
    text in RAM would give the data flags of its own, and `ld.lld` would
    load the variables in a part of their own, so PHDRS names the two parts
    that `asc_elf2fw` takes.
*/

OUTPUT_FORMAT("elf32-alm")
ENTRY(_start)

PHDRS
{
    text PT_LOAD;
    data PT_LOAD;
}

SECTIONS
{
    .text 0x80800000 : { *start.o(.text) } :text
    _etext = .;

    .data 0x80001000 : { *(.text .text.*) *(.data .data.*) *(.rodata .rodata.*) . = ALIGN(4); } :data
    _edata = .;

    .bss : { *(.bss .bss.*) *(COMMON) . = ALIGN(4); } :data
    _end = .;
}
