/*
    The layout of a kernel with the debug server. The server writes its
    breakpoints into the kernel's code, which the boot ROM cannot hold, so
    the code goes into RAM with the variables, and the ROM keeps only the
    jump of `boot.s` at the CPU's first instruction. The bridge copies the
    part in RAM there before the CPU starts, as it does with the variables.

    The server's code and the way into it, which no breakpoint may stop,
    lie together between `_gdb_text` and `_gdb_etext`.
*/

OUTPUT_FORMAT("elf32-alm")
ENTRY(_boot)

PHDRS
{
    rom PT_LOAD;
    ram PT_LOAD;
}

SECTIONS
{
    .boot 0x80800000 : { *sys/debug/boot.o(.text) } :rom

    .text 0x80001000 : {
        _gdb_text = .;
        *sys/debug/*.o(.text .text.*)
        *sys/isr.o(.text .text.*)
        *sys/isr_handler.o(.text .text.*)
        _gdb_etext = .;
        *(.text .text.*)
    } :ram
    _etext = .;

    .data : { *(.data .data.*) *(.rodata .rodata.*) } :ram
    _edata = .;

    .bss : { *(.bss .bss.*) *(COMMON) } :ram
    _end = .;
}
