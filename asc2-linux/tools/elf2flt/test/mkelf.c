/*
    mkelf: writes the program of `prog.h` as an ELF file, as a linker leaves
    it when it keeps the relocations (`--emit-relocs`). The file is the input
    of alm-elf2flt in its test.

    The first argument names the program to write: `good`, or one that
    alm-elf2flt must refuse:

        apart     another instruction stands between the `li` and the `lih` of the first pair
        zero      the first pair holds the address 0
        stale     a symbol has moved since the linker wrote its address
        norelocs  the linker has not kept the relocations
        object    the file is an object file, which no linker has linked
*/

#include "prog.h"

#define PROGRAM_NAME "mkelf"

#define ELF_SEC_NOBITS 8 // a section that has no bytes in the file, which `asc.h` leaves out

// The sections of the file, in the order of their headers. The first four
// after the empty one have the numbers that `prog.h` gives them.
enum
{
    SEC_NULL,
    SEC_TEXT,
    SEC_CONSTS,
    SEC_DATA,
    SEC_BSS,
    SEC_RELA_TEXT,
    SEC_RELA_CONSTS,
    SEC_RELA_DATA,
    SEC_SYMTAB,
    SEC_STRTAB,
    SEC_SHSTRTAB,
    SECS
};

static const char *sec_names[SECS] = {
    "", ".text", ".rodata", ".data", ".bss", ".rela.text", ".rela.rodata", ".rela.data", ".symtab", ".strtab", ".shstrtab"
};

// The file as it grows: every section is added at its end.
static uint8_t file[65536];
static size_t file_size = sizeof(elf_header_t);

static uint32_t add(const void *bytes, size_t size)
{
    assert(file_size + size <= sizeof(file));

    uint32_t offset = (uint32_t) file_size;
    memcpy(file + file_size, bytes, size);
    file_size += (size + 3) & ~(size_t) 3;

    return offset;
}

// Adds the relocations of the places from `start` to `end` as one section.
static void add_relas(elf_sec_header_t *sec, uint32_t sec_num, uint32_t start, uint32_t end)
{
    sec->type = ELF_SEC_RELA;
    sec->flags = ELF_SEC_FLAG_INFO;
    sec->link = SEC_SYMTAB;
    sec->info = sec_num;
    sec->addralign = 4;
    sec->entsize = sizeof(elf_rela_t);
    sec->offset = (uint32_t) file_size;

    for (size_t i = 0; i < PROG_RELOCS; ++i) {
        const prog_reloc_t *reloc = &prog_relocs[i];
        if (reloc->addr < start || reloc->addr >= end) {
            continue;
        }

        // The symbol 0 of a symbol table is the empty one.
        elf_rela_t rela = {
            .offset = reloc->addr,
            .info = ((uint32_t) reloc->sym + 1) << 8 | reloc->type,
            .addend = reloc->addend
        };
        add(&rela, sizeof(rela));
        sec->size += sizeof(rela);
    }
}

int main(int argc, char *argv[])
{
    if (argc != 3) {
        fputs("Usage: " PROGRAM_NAME " good|apart|zero|stale|norelocs|object output_file\n", stderr);
        return EXIT_FAILURE;
    }

    const char *kind = argv[1];
    bool stale = false;
    bool no_relocs = false;
    uint16_t type = ELF_TYPE_EXEC;

    if (strcmp(kind, "apart") == 0) {
        // li message r0; li 0x1234 r6; lih message r0
        uint32_t word = prog_text[1];
        prog_text[1] = prog_text[2];
        prog_text[2] = word;
        prog_relocs[1].addr = 0x0000000c;
    } else if (strcmp(kind, "zero") == 0) {
        prog_relocs[0].addend = -(int32_t) prog_syms[PROG_SYM_MESSAGE].value;
        prog_relocs[1].addend = prog_relocs[0].addend;
    } else if (strcmp(kind, "stale") == 0) {
        stale = true;
    } else if (strcmp(kind, "norelocs") == 0) {
        no_relocs = true;
    } else if (strcmp(kind, "object") == 0) {
        type = ELF_TYPE_REL;
    } else if (strcmp(kind, "good") != 0) {
        fprintf(stderr, PROGRAM_NAME ": invalid kind of program: '%s'\n", kind);
        return EXIT_FAILURE;
    }

    static uint8_t image[PROG_FLAT_DATA_END];
    prog_link(image);

    if (stale) {
        prog_syms[PROG_SYM_COUNTER].value += 4;
    }

    elf_sec_header_t secs[SECS] = { 0 };

    secs[SEC_TEXT] = (elf_sec_header_t) {
        .type = ELF_SEC_PROGBITS, .flags = ELF_SEC_FLAG_ALLOC | ELF_SEC_FLAG_EXEC,
        .addr = PROG_TEXT_ADDR, .size = PROG_TEXT_SIZE, .addralign = 4,
        .offset = add(image + PROG_TEXT_ADDR, PROG_TEXT_SIZE)
    };
    secs[SEC_CONSTS] = (elf_sec_header_t) {
        .type = ELF_SEC_PROGBITS, .flags = ELF_SEC_FLAG_ALLOC,
        .addr = PROG_CONSTS_ADDR, .size = PROG_CONSTS_SIZE, .addralign = 4,
        .offset = add(image + PROG_CONSTS_ADDR, PROG_CONSTS_SIZE)
    };
    secs[SEC_DATA] = (elf_sec_header_t) {
        .type = ELF_SEC_PROGBITS, .flags = ELF_SEC_FLAG_ALLOC | ELF_SEC_FLAG_WRITE,
        .addr = PROG_DATA_ADDR, .size = PROG_DATA_SIZE, .addralign = 32,
        .offset = add(image + PROG_DATA_ADDR, PROG_DATA_SIZE)
    };
    // The variables without a value have no bytes in the file.
    secs[SEC_BSS] = (elf_sec_header_t) {
        .type = ELF_SEC_NOBITS, .flags = ELF_SEC_FLAG_ALLOC | ELF_SEC_FLAG_WRITE,
        .addr = PROG_BSS_ADDR, .size = PROG_BSS_SIZE, .addralign = 16,
        .offset = (uint32_t) file_size
    };

    if (!no_relocs) {
        add_relas(&secs[SEC_RELA_TEXT], SEC_TEXT, PROG_TEXT_ADDR, PROG_CONSTS_ADDR);
        add_relas(&secs[SEC_RELA_CONSTS], SEC_CONSTS, PROG_CONSTS_ADDR, PROG_DATA_ADDR);
        add_relas(&secs[SEC_RELA_DATA], SEC_DATA, PROG_DATA_ADDR, PROG_BSS_ADDR);
    }

    // The symbols and their names. The first symbol and the first name are
    // empty, and the names are strings one after another.
    static elf_sym_t syms[PROG_SYMS + 1];
    static char names[PROG_SYMS * 16] = "";
    size_t names_size = 1;

    for (size_t i = 0; i < PROG_SYMS; ++i) {
        syms[i + 1] = (elf_sym_t) {
            .name = (uint32_t) names_size,
            .value = prog_syms[i].value,
            .info = (uint8_t) (ELF_SYM_GLOBAL << 4 | ELF_SYM_NOTYPE),
            .shndx = prog_syms[i].sec
        };
        strcpy(names + names_size, prog_syms[i].name);
        names_size += strlen(prog_syms[i].name) + 1;
    }

    secs[SEC_SYMTAB] = (elf_sec_header_t) {
        .type = ELF_SEC_SYMTAB, .link = SEC_STRTAB, .info = 1,
        .size = sizeof(syms), .addralign = 4, .entsize = sizeof(elf_sym_t),
        .offset = add(syms, sizeof(syms))
    };
    secs[SEC_STRTAB] = (elf_sec_header_t) {
        .type = ELF_SEC_STRTAB, .size = (uint32_t) names_size, .addralign = 1,
        .offset = add(names, names_size)
    };

    static char sec_strings[SECS * 16] = "";
    size_t sec_strings_size = 1;

    for (size_t i = 1; i < SECS; ++i) {
        secs[i].name = (uint32_t) sec_strings_size;
        strcpy(sec_strings + sec_strings_size, sec_names[i]);
        sec_strings_size += strlen(sec_names[i]) + 1;
    }

    secs[SEC_SHSTRTAB] = (elf_sec_header_t) {
        .name = secs[SEC_SHSTRTAB].name,
        .type = ELF_SEC_STRTAB, .size = (uint32_t) sec_strings_size, .addralign = 1,
        .offset = add(sec_strings, sec_strings_size)
    };

    elf_header_t header = {
        .ident = { 0x7f, 'E', 'L', 'F', ELF_CLASS_32, ELF_DATA_LSB, ELF_VERSION },
        .type = type,
        .machine = ELF_MACHINE_ALM,
        .version = ELF_VERSION,
        .entry = PROG_ENTRY,
        .shoff = add(secs, sizeof(secs)),
        .ehsize = sizeof(elf_header_t),
        .shentsize = sizeof(elf_sec_header_t),
        .shnum = SECS,
        .shstrndx = SEC_SHSTRTAB
    };
    memcpy(file, &header, sizeof(header));

    FILE *out_file = fopen(argv[2], "wb");
    if (out_file == NULL) {
        perror(PROGRAM_NAME ": failed to open the output file");
        return EXIT_FAILURE;
    }

    if (fwrite(file, file_size, 1, out_file) != 1 || fclose(out_file) != 0) {
        fputs(PROGRAM_NAME ": failed to write the program\n", stderr);
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
