/*
    flat.ld: lays out a program of Linux without an MMU as the flat format
    wants it, for `ld.lld`. alm-elf2flt of `../tools/elf2flt` turns the
    linked program into the flat file; `../linux/arch/alm/include/asm/flat.h`
    describes the format.

    The program is linked to run at the address 0: the text and the
    constants, the data, and the variables without a starting value, one
    after another. The kernel loads it elsewhere and corrects every address
    that it holds.
*/

ENTRY(_start)

SECTIONS
{
    /* The kernel leaves an address of 0 as it is, so nothing has it. */
    . = 4;

    .text : {
        *(.text .text.*)
    }

    .rodata : {
        *(.rodata .rodata.*)
    }

    /* The kernel loads the data at a multiple of 32. */
    . = ALIGN(32);

    .data : {
        *(.data .data.*)

        /* The functions that the start of a program calls before main() */
        . = ALIGN(4);
        __preinit_array_start = .;
        KEEP(*(.preinit_array))
        __preinit_array_end = .;
        __init_array_start = .;
        KEEP(*(.init_array .init_array.*))
        __init_array_end = .;
        __fini_array_start = .;
        KEEP(*(.fini_array .fini_array.*))
        __fini_array_end = .;
    }

    .bss : {
        *(.bss .bss.*)
        *(COMMON)
    }

    /DISCARD/ : {
        *(.comment)
        *(.note .note.*)
        *(.eh_frame)
    }
}
