/*
    The program of the test of alm-elf2flt, as a linker would lay it out with
    `user/flat.ld`. `mkelf.c` writes it as an ELF file, and `check.c` knows
    from here what the flat file made from it must hold.

    The program is never run. It has one place of every kind that
    alm-elf2flt meets:

        text    00000004  _start:  li   message r0        a pair that names the text
                0000000c           li   0x1234 r6         a number
                00000010           li   counter r1        a pair that names the data
                00000018           li   buffer+0x8004 r2  a pair whose lower half has the sign bit
                00000020           li   last r3           a pair whose upper half is not 0
                00000028           li   end r4            a pair that names the end of the program
                00000030           li   absent r5         a symbol that nothing defines: the address 0
                00000038           call helper            a distance
                0000003c           jmp  _start            a distance
                00000040  helper:  ret
        consts  00000044  message: .asciz "flat"
                0000004c  table:   .long helper           a word in the text that names the text
                00000050           .long counter          a word in the text that names the data
        data    00000060  counter: .long 0x7
                00000064  pointer: .long message          a word in the data that names the text
                00000068           .long pointer          a word that names the data
                0000006c           .long buffer+0x4       a word that names a variable without a value
                00000070           .long absent           the address 0
                00000074           .long limit            a symbol that is a number, 0x1000
                00000078           .byte 0x1
                00000079           .long last             a word at an odd address
                0000007d           .byte 0x2
        bss     00000080  buffer:  0x12000 bytes
                00012070  last:
                00012080  end:

    Every `li` of an address above is the pair of `li` and `lih`.
*/

#ifndef PROG_H
#define PROG_H

#include "../../../../asc2-emulated/asc.h"

/* Sections */

#define PROG_TEXT_ADDR   0x00000004 // the instructions
#define PROG_CONSTS_ADDR 0x00000044 // the constants, which are a part of the text of a flat file
#define PROG_DATA_ADDR   0x00000060
#define PROG_BSS_ADDR    0x00000080

#define PROG_TEXT_SIZE   0x40
#define PROG_CONSTS_SIZE 0x10
#define PROG_DATA_SIZE   0x1e
#define PROG_BSS_SIZE    0x12000

// The three numbers of a flat file: where the text ends and the data
// starts, where the data ends, rounded up to a word, and where the program
// ends.
#define PROG_FLAT_TEXT_SIZE 0x00000060
#define PROG_FLAT_DATA_END  0x00000080
#define PROG_FLAT_BSS_END   0x00012080

#define PROG_ENTRY PROG_TEXT_ADDR

/* Symbols */

#define PROG_SEC_TEXT   1 // the section numbers of the ELF file
#define PROG_SEC_CONSTS 2
#define PROG_SEC_DATA   3
#define PROG_SEC_BSS    4
#define PROG_SEC_UNDEF  0
#define PROG_SEC_ABS    0xfff1

enum
{
    PROG_SYM_START,
    PROG_SYM_HELPER,
    PROG_SYM_MESSAGE,
    PROG_SYM_COUNTER,
    PROG_SYM_POINTER,
    PROG_SYM_BUFFER,
    PROG_SYM_LAST,
    PROG_SYM_END,
    PROG_SYM_ABSENT,
    PROG_SYM_LIMIT,
    PROG_SYMS
};

typedef struct prog_sym
{
    const char *name;
    uint32_t value;
    uint16_t sec;
} prog_sym_t;

static prog_sym_t prog_syms[PROG_SYMS] = {
    [PROG_SYM_START]   = { "_start",  0x00000004, PROG_SEC_TEXT   },
    [PROG_SYM_HELPER]  = { "helper",  0x00000040, PROG_SEC_TEXT   },
    [PROG_SYM_MESSAGE] = { "message", 0x00000044, PROG_SEC_CONSTS },
    [PROG_SYM_COUNTER] = { "counter", 0x00000060, PROG_SEC_DATA   },
    [PROG_SYM_POINTER] = { "pointer", 0x00000064, PROG_SEC_DATA   },
    [PROG_SYM_BUFFER]  = { "buffer",  0x00000080, PROG_SEC_BSS    },
    [PROG_SYM_LAST]    = { "last",    0x00012070, PROG_SEC_BSS    },
    [PROG_SYM_END]     = { "end",     0x00012080, PROG_SEC_BSS    },
    [PROG_SYM_ABSENT]  = { "absent",  0x00000000, PROG_SEC_UNDEF  },
    [PROG_SYM_LIMIT]   = { "limit",   0x00001000, PROG_SEC_ABS    }
};

/* Contents */

#define PROG_LI(reg)  ((uint32_t) (CPU_MNEM_MOV  | CPU_OPC_IMM) | (uint32_t) (reg) << 8)
#define PROG_LIH(reg) ((uint32_t) (CPU_MNEM_LIH  | CPU_OPC_IMM) | (uint32_t) (reg) << 8)
#define PROG_CALL     ((uint32_t) (CPU_MNEM_CALL | CPU_OPC_IMM))
#define PROG_JMP      ((uint32_t) (CPU_MNEM_JMP  | CPU_OPC_IMM))
#define PROG_RET      ((uint32_t) CPU_MNEM_RET)

// The instructions before the linker has put an address into any of them.
static uint32_t prog_text[PROG_TEXT_SIZE / 4] = {
    PROG_LI(CPU_REG_R0), PROG_LIH(CPU_REG_R0),
    PROG_LI(CPU_REG_R6) | 0x1234u << 16,
    PROG_LI(CPU_REG_R1), PROG_LIH(CPU_REG_R1),
    PROG_LI(CPU_REG_R2), PROG_LIH(CPU_REG_R2),
    PROG_LI(CPU_REG_R3), PROG_LIH(CPU_REG_R3),
    PROG_LI(CPU_REG_R4), PROG_LIH(CPU_REG_R4),
    PROG_LI(CPU_REG_R5), PROG_LIH(CPU_REG_R5),
    PROG_CALL,
    PROG_JMP,
    PROG_RET
};

static const uint8_t prog_consts[PROG_CONSTS_SIZE] = { 'f', 'l', 'a', 't' };

static const uint8_t prog_data[PROG_DATA_SIZE] = {
    [0x00] = 0x07,
    [0x18] = 0x01,
    [0x1d] = 0x02
};

/* Relocations */

typedef struct prog_reloc
{
    uint32_t addr;
    uint32_t type;
    int sym;
    int32_t addend;
} prog_reloc_t;

static prog_reloc_t prog_relocs[] = {
    { 0x00000004, ELF_RELOC_ALM_LO16,  PROG_SYM_MESSAGE, 0      },
    { 0x00000008, ELF_RELOC_ALM_HI16,  PROG_SYM_MESSAGE, 0      },
    { 0x00000010, ELF_RELOC_ALM_LO16,  PROG_SYM_COUNTER, 0      },
    { 0x00000014, ELF_RELOC_ALM_HI16,  PROG_SYM_COUNTER, 0      },
    { 0x00000018, ELF_RELOC_ALM_LO16,  PROG_SYM_BUFFER,  0x8004 },
    { 0x0000001c, ELF_RELOC_ALM_HI16,  PROG_SYM_BUFFER,  0x8004 },
    { 0x00000020, ELF_RELOC_ALM_LO16,  PROG_SYM_LAST,    0      },
    { 0x00000024, ELF_RELOC_ALM_HI16,  PROG_SYM_LAST,    0      },
    { 0x00000028, ELF_RELOC_ALM_LO16,  PROG_SYM_END,     0      },
    { 0x0000002c, ELF_RELOC_ALM_HI16,  PROG_SYM_END,     0      },
    { 0x00000030, ELF_RELOC_ALM_LO16,  PROG_SYM_ABSENT,  0      },
    { 0x00000034, ELF_RELOC_ALM_HI16,  PROG_SYM_ABSENT,  0      },
    { 0x00000038, ELF_RELOC_ALM_REL16, PROG_SYM_HELPER,  0      },
    { 0x0000003c, ELF_RELOC_ALM_REL16, PROG_SYM_START,   0      },
    { 0x0000004c, ELF_RELOC_ALM_32,    PROG_SYM_HELPER,  0      },
    { 0x00000050, ELF_RELOC_ALM_32,    PROG_SYM_COUNTER, 0      },
    { 0x00000064, ELF_RELOC_ALM_32,    PROG_SYM_MESSAGE, 0      },
    { 0x00000068, ELF_RELOC_ALM_32,    PROG_SYM_POINTER, 0      },
    { 0x0000006c, ELF_RELOC_ALM_32,    PROG_SYM_BUFFER,  0x4    },
    { 0x00000070, ELF_RELOC_ALM_32,    PROG_SYM_ABSENT,  0      },
    { 0x00000074, ELF_RELOC_ALM_32,    PROG_SYM_LIMIT,   0      },
    { 0x00000079, ELF_RELOC_ALM_32,    PROG_SYM_LAST,    0      }
};

#define PROG_RELOCS (sizeof(prog_relocs) / sizeof(prog_relocs[0]))

// What a relocation puts into its place: S + A.
static uint32_t prog_value(const prog_reloc_t *reloc)
{
    return prog_syms[reloc->sym].value + (uint32_t) reloc->addend;
}

// Whether the kernel must change the place: it holds an address of the
// program, and it is the first word of the place.
static bool prog_is_relocated(const prog_reloc_t *reloc)
{
    uint16_t sec = prog_syms[reloc->sym].sec;

    return sec != PROG_SEC_UNDEF && sec != PROG_SEC_ABS &&
           (reloc->type == ELF_RELOC_ALM_32 || reloc->type == ELF_RELOC_ALM_LO16);
}

static uint32_t prog_read32(const uint8_t *bytes)
{
    return (uint32_t) bytes[0] | (uint32_t) bytes[1] << 8 | (uint32_t) bytes[2] << 16 | (uint32_t) bytes[3] << 24;
}

static void prog_write32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t) value;
    bytes[1] = (uint8_t) (value >> 8);
    bytes[2] = (uint8_t) (value >> 16);
    bytes[3] = (uint8_t) (value >> 24);
}

// Does the work of the linker: fills `image`, the PROG_FLAT_DATA_END bytes
// of the text and the data from the address 0, and puts the value of every
// relocation into its place.
static void prog_link(uint8_t *image)
{
    memset(image, 0, PROG_FLAT_DATA_END);

    for (size_t i = 0; i < PROG_TEXT_SIZE / 4; ++i) {
        prog_write32(image + PROG_TEXT_ADDR + i * 4, prog_text[i]);
    }
    memcpy(image + PROG_CONSTS_ADDR, prog_consts, PROG_CONSTS_SIZE);
    memcpy(image + PROG_DATA_ADDR, prog_data, PROG_DATA_SIZE);

    for (size_t i = 0; i < PROG_RELOCS; ++i) {
        const prog_reloc_t *reloc = &prog_relocs[i];
        uint8_t *place = image + reloc->addr;
        uint32_t value = prog_value(reloc);
        uint32_t word = prog_read32(place) & 0x0000ffff;

        switch (reloc->type) {
            case ELF_RELOC_ALM_32:
                prog_write32(place, value);
                break;
            case ELF_RELOC_ALM_LO16:
                prog_write32(place, word | value << 16);
                break;
            case ELF_RELOC_ALM_HI16:
                prog_write32(place, word | (value & 0xffff0000));
                break;
            case ELF_RELOC_ALM_REL16:
                prog_write32(place, word | (((value - reloc->addr) / 4) & 0xffff) << 16);
                break;
        }
    }
}

#endif
