/*
    alm-elf2flt: turns a linked program into a file in the flat format.

    Linux without an MMU cannot give every program the addresses that it was
    linked for: a program runs wherever the kernel has found memory. Such a
    program is a file in the flat format (bFLT, version 4): a header, the
    text, the data, and the relocations, the list of the places that hold an
    address of the program. The kernel adds to each one the address where the
    program went. `../../linux/arch/alm/include/asm/flat.h` describes the
    format, and the kernel and this tool share its definitions.

    The program is an ELF file that the linker has laid out as the format
    wants, with the script `../../user/flat.ld`, and in which it has kept the
    relocations of the object files, with `--emit-relocs`:

        0             four bytes that are kept free
        4             the text and the constants
        text_size     the data, at a multiple of 32
        data_end      the variables without a starting value
        bss_end

    The tool copies the text and the data as they are and turns every
    relocation of the linker into what the kernel needs:

        a 32-bit word      one relocation; the word gets its high byte first
        `li` and `lih`     one relocation with the mark of a pair; the two
                           instructions stay as they are
        a jump or `call`   nothing: it holds a distance in the text, which
                           is the same wherever the text goes

    It refuses a program that the kernel would relocate wrongly, such as one
    whose `lih` does not follow its `li`, and then writes no file.
*/

#include "../../../asc2-emulated/asc.h"
#include "../../linux/arch/alm/include/asm/flat.h"

#define PROGRAM_NAME "alm-elf2flt"

/* ELF */

// The parts of the format that `asc.h` leaves out, since no other tool reads them
#define ELF_SEC_NOBITS 8      // a section that has no bytes in the file
#define ELF_SYM_UNDEF  0      // section number of a symbol that no object file defines
#define ELF_SYM_ABS    0xfff1 // section number of a symbol whose value is a plain number

#define ELF_RELA_SYM(info)  ((info) >> 8)
#define ELF_RELA_TYPE(info) ((info) & 0xff)

/* The Flat Format */

// The header is `struct flat_hdr` of include/linux/flat.h of the kernel
#define FLAT_HEADER_SIZE 64
#define FLAT_VERSION     4
#define FLAT_FLAG_RAM    0x1        // the kernel reads the whole file into RAM, where it can change the text
#define FLAT_STACK_SIZE  4096       // bytes of the stack unless `-s` gives another number
#define FLAT_MAX_SIZE    0x0fffffff // the kernel refuses a larger text, data, or stack

// The kernel loads the header at the start of a page, with the text after
// it, and the data at a multiple of 32 (`FLAT_DATA_ALIGN` of
// fs/binfmt_flat.c). A section keeps its alignment in memory up to these.
#define FLAT_TEXT_ALIGN 64
#define FLAT_DATA_ALIGN 32

/* The Program */

typedef struct program
{
    const uint8_t *bytes; // the ELF file
    size_t size;

    elf_header_t header;
    elf_sec_header_t *secs;

    uint32_t text_size; // the text is the addresses from 0 to here,
    uint32_t data_end;  // the data from there to here,
    uint32_t bss_end;   // and the variables without a value from there to here
    uint8_t *image;     // the bytes of the text and the data
} program_t;

// A relocation of the linker: the address of the place, the type, and the
// value S + A that the linker has put there. A value that is not an address
// of the program stays the same wherever the program goes.
typedef struct place
{
    uint32_t addr;
    uint32_t type;
    uint32_t value;
    bool fixed;
} place_t;

static uint8_t *read_file(const char *path, size_t *size)
{
    assert(path != NULL);
    assert(size != NULL);

    uint8_t *bytes = NULL;

    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        perror(PROGRAM_NAME ": failed to open the program");
        return NULL;
    }

    long file_size = 0;
    if (fseek(file, 0, SEEK_END) != 0 || (file_size = ftell(file)) < 0 || fseek(file, 0, SEEK_SET) != 0) {
        perror(PROGRAM_NAME ": failed to find the size of the program");
        goto end;
    }

    bytes = (uint8_t *) malloc(file_size > 0 ? (size_t) file_size : 1);
    if (bytes == NULL) {
        perror(PROGRAM_NAME ": not enough memory to read the program");
        goto end;
    }

    if (file_size > 0 && fread(bytes, (size_t) file_size, 1, file) != 1) {
        fputs(PROGRAM_NAME ": failed to read the program\n", stderr);
        free(bytes);
        bytes = NULL;
        goto end;
    }

    *size = (size_t) file_size;

end:
    fclose(file);

    return bytes;
}

static bool is_alm_program(const elf_header_t *header)
{
    assert(header != NULL);

    return header->ident[0] == 0x7f && header->ident[1] == 'E' && header->ident[2] == 'L' && header->ident[3] == 'F' &&
           header->ident[4] == ELF_CLASS_32 && header->ident[5] == ELF_DATA_LSB &&
           header->type == ELF_TYPE_EXEC && header->machine == ELF_MACHINE_ALM;
}

// Whether `count` records of `record_size` bytes at `offset` are inside a file of `size` bytes.
static bool is_inside(size_t size, uint32_t offset, uint32_t count, size_t record_size)
{
    return offset <= size && count <= (size - offset) / record_size;
}

static uint32_t read_le32(const uint8_t *bytes)
{
    return (uint32_t) bytes[0] | (uint32_t) bytes[1] << 8 | (uint32_t) bytes[2] << 16 | (uint32_t) bytes[3] << 24;
}

static void write_be32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t) (value >> 24);
    bytes[1] = (uint8_t) (value >> 16);
    bytes[2] = (uint8_t) (value >> 8);
    bytes[3] = (uint8_t) value;
}

/* Sections */

static bool read_secs(program_t *prog)
{
    assert(prog != NULL);

    const elf_header_t *header = &prog->header;

    if (header->shnum == 0 || header->shentsize != sizeof(elf_sec_header_t) ||
        !is_inside(prog->size, header->shoff, header->shnum, sizeof(elf_sec_header_t))) {
        fputs(PROGRAM_NAME ": the section headers are not inside the file\n", stderr);
        return false;
    }

    prog->secs = (elf_sec_header_t *) malloc(header->shnum * sizeof(elf_sec_header_t));
    if (prog->secs == NULL) {
        perror(PROGRAM_NAME ": not enough memory for the section headers");
        return false;
    }
    memcpy(prog->secs, prog->bytes + header->shoff, header->shnum * sizeof(elf_sec_header_t));

    for (size_t i = 0; i < header->shnum; ++i) {
        const elf_sec_header_t *sec = &prog->secs[i];

        if (sec->type != ELF_SEC_NOBITS && !is_inside(prog->size, sec->offset, sec->size, 1)) {
            fprintf(stderr, PROGRAM_NAME ": the section %zu is not inside the file\n", i);
            return false;
        }
    }

    return true;
}

// A section of the program in memory: the linker has given it an address.
static bool is_loaded(const elf_sec_header_t *sec)
{
    return (sec->flags & ELF_SEC_FLAG_ALLOC) != 0 && sec->size > 0;
}

// Finds where the text, the data, and the variables without a value end,
// checks that they lie in this order, and copies the text and the data.
static bool lay_out(program_t *prog)
{
    assert(prog != NULL);

    uint32_t first      = UINT32_MAX; // the lowest address of the program
    uint32_t text_end   = 0;
    uint32_t data_start = UINT32_MAX; // the lowest address that the program writes to
    uint32_t data_end   = 0;
    uint32_t bss_start  = UINT32_MAX;
    uint32_t bss_end    = 0;

    for (size_t i = 0; i < prog->header.shnum; ++i) {
        const elf_sec_header_t *sec = &prog->secs[i];
        if (!is_loaded(sec)) {
            continue;
        }

        if (sec->addr > FLAT_MAX_SIZE || sec->size > FLAT_MAX_SIZE) {
            fprintf(stderr, PROGRAM_NAME ": the section at 0x%08x is beyond what the kernel loads; "
                            "link the program with flat.ld\n", (unsigned) sec->addr);
            return false;
        }

        uint32_t end = sec->addr + sec->size;
        bool writable = (sec->flags & ELF_SEC_FLAG_WRITE) != 0;

        if (sec->addr < first) {
            first = sec->addr;
        }

        if (!writable && sec->type != ELF_SEC_NOBITS) {
            if (end > text_end) {
                text_end = end;
            }
        } else if (sec->type != ELF_SEC_NOBITS) {
            if (sec->addr < data_start) {
                data_start = sec->addr;
            }
            if (end > data_end) {
                data_end = end;
            }
        } else {
            if (sec->addr < bss_start) {
                bss_start = sec->addr;
            }
            if (end > bss_end) {
                bss_end = end;
            }
        }
    }

    if (text_end == 0) {
        fputs(PROGRAM_NAME ": the program has no text\n", stderr);
        return false;
    }

    // The kernel does not relocate an address of 0, so nothing may have it.
    if (first < 4) {
        fprintf(stderr, PROGRAM_NAME ": a section is at 0x%08x, and the first four bytes of a program must be free; "
                        "link the program with flat.ld\n", (unsigned) first);
        return false;
    }

    // A program without data keeps the places of the two that it lacks.
    if (data_end == 0) {
        data_start = bss_end != 0 ? bss_start : (text_end + 3) & ~(uint32_t) 3;
        data_end = data_start;
    }
    if (bss_end == 0) {
        bss_start = data_end;
        bss_end = data_end;
    }

    if (text_end > data_start || data_end > bss_start) {
        fputs(PROGRAM_NAME ": the text, the data, and the variables without a value are not in this order; "
              "link the program with flat.ld\n", stderr);
        return false;
    }

    // The relocations follow the data in the file and in memory, where the
    // kernel reads them as words. A byte that this adds to the data is one
    // of the variables without a value, and it is zero as they are.
    data_end = (data_end + 3) & ~(uint32_t) 3;
    if (bss_end < data_end) {
        bss_end = data_end;
    }

    for (size_t i = 0; i < prog->header.shnum; ++i) {
        const elf_sec_header_t *sec = &prog->secs[i];
        if (!is_loaded(sec) || sec->addralign <= 1) {
            continue;
        }

        bool in_text = sec->addr < data_start;
        uint32_t offset = in_text ? sec->addr : sec->addr - data_start;
        uint32_t limit = in_text ? FLAT_TEXT_ALIGN : FLAT_DATA_ALIGN;

        if (sec->addralign > limit || offset % sec->addralign != 0) {
            fprintf(stderr, PROGRAM_NAME ": the section at 0x%08x is aligned to %u bytes, "
                            "and the kernel would load it at another multiple; link the program with flat.ld\n",
                    (unsigned) sec->addr, (unsigned) sec->addralign);
            return false;
        }
    }

    prog->text_size = data_start;
    prog->data_end = data_end;
    prog->bss_end = bss_end;

    prog->image = (uint8_t *) calloc(data_end, 1);
    if (prog->image == NULL) {
        perror(PROGRAM_NAME ": not enough memory for the program");
        return false;
    }

    for (size_t i = 0; i < prog->header.shnum; ++i) {
        const elf_sec_header_t *sec = &prog->secs[i];
        if (is_loaded(sec) && sec->type != ELF_SEC_NOBITS) {
            memcpy(prog->image + sec->addr, prog->bytes + sec->offset, sec->size);
        }
    }

    return true;
}

/* Relocations */

static int compare_places(const void *a, const void *b)
{
    const place_t *first = (const place_t *) a;
    const place_t *second = (const place_t *) b;

    return first->addr < second->addr ? -1 : first->addr > second->addr;
}

// Reads the relocations that the linker has kept for the loaded sections
// and sorts them by the address of the place.
static bool read_places(const program_t *prog, place_t **places, size_t *count)
{
    assert(prog != NULL);
    assert(places != NULL);
    assert(count != NULL);

    const elf_header_t *header = &prog->header;

    size_t total = 0;
    bool kept = false;
    for (size_t i = 0; i < header->shnum; ++i) {
        if (prog->secs[i].type == ELF_SEC_RELA) {
            total += prog->secs[i].size / sizeof(elf_rela_t);
            kept = true;
        }
    }

    // Any program that names one of its own addresses has relocations.
    if (!kept) {
        fputs(PROGRAM_NAME ": the program has no relocations; link it with --emit-relocs\n", stderr);
        return false;
    }

    place_t *list = (place_t *) malloc((total > 0 ? total : 1) * sizeof(place_t));
    if (list == NULL) {
        perror(PROGRAM_NAME ": not enough memory for the relocations");
        return false;
    }

    size_t n = 0;
    for (size_t i = 0; i < header->shnum; ++i) {
        const elf_sec_header_t *rela_sec = &prog->secs[i];
        if (rela_sec->type != ELF_SEC_RELA) {
            continue;
        }

        if (rela_sec->info >= header->shnum || rela_sec->link >= header->shnum ||
            prog->secs[rela_sec->link].type != ELF_SEC_SYMTAB) {
            fprintf(stderr, PROGRAM_NAME ": the relocation section %zu names no section or no symbol table\n", i);
            goto fail;
        }

        // The relocations of a section that is not loaded, such as the
        // debugging information, name nothing in memory.
        if (!is_loaded(&prog->secs[rela_sec->info])) {
            continue;
        }

        const elf_sec_header_t *sym_sec = &prog->secs[rela_sec->link];
        size_t sym_count = sym_sec->size / sizeof(elf_sym_t);

        for (size_t j = 0; j < rela_sec->size / sizeof(elf_rela_t); ++j) {
            elf_rela_t rela;
            memcpy(&rela, prog->bytes + rela_sec->offset + j * sizeof(rela), sizeof(rela));

            if (ELF_RELA_TYPE(rela.info) == ELF_RELOC_ALM_NONE) {
                continue;
            }

            if (ELF_RELA_SYM(rela.info) >= sym_count) {
                fprintf(stderr, PROGRAM_NAME ": the relocation at 0x%08x names no symbol\n", (unsigned) rela.offset);
                goto fail;
            }

            elf_sym_t sym;
            memcpy(&sym, prog->bytes + sym_sec->offset + ELF_RELA_SYM(rela.info) * sizeof(sym), sizeof(sym));

            // In a linked program the value of a symbol is its address, and
            // the address of a place is the offset of its relocation. A
            // symbol that nothing defines is a weak one, and its address is 0.
            list[n].addr = rela.offset;
            list[n].type = ELF_RELA_TYPE(rela.info);
            list[n].value = sym.value + (uint32_t) rela.addend;
            list[n].fixed = sym.shndx == ELF_SYM_UNDEF || sym.shndx == ELF_SYM_ABS;
            ++n;
        }
    }

    qsort(list, n, sizeof(place_t), compare_places);

    *places = list;
    *count = n;

    return true;

fail:
    free(list);

    return false;
}

// Checks the address in a place against the program: the kernel leaves an
// address of 0 as it is and refuses one beyond the end of the program.
static bool is_relocatable(const program_t *prog, const place_t *place)
{
    if (place->value == 0 || place->value > prog->bss_end) {
        fprintf(stderr, PROGRAM_NAME ": the place at 0x%08x holds the address 0x%08x, "
                        "which the kernel cannot relocate; the program has the addresses from 4 to 0x%08x\n",
                (unsigned) place->addr, (unsigned) place->value, (unsigned) prog->bss_end);
        return false;
    }

    return true;
}

// Turns the relocations of the linker into those of the flat format, in
// `relocs`, and gives the words of the image the byte order of the format.
// The relocations are sorted by address, so the `lih` of a pair comes right
// after its `li`.
static bool convert_places(program_t *prog, const place_t *places, size_t count, uint32_t *relocs, size_t *reloc_count)
{
    assert(prog != NULL);
    assert(places != NULL);
    assert(relocs != NULL);
    assert(reloc_count != NULL);

    size_t n = 0;
    uint32_t free_from = 0; // the end of the place before this one

    for (size_t i = 0; i < count; ++i) {
        const place_t *place = &places[i];

        if (place->addr < free_from) {
            fprintf(stderr, PROGRAM_NAME ": two relocations name the place at 0x%08x\n", (unsigned) place->addr);
            return false;
        }

        if (place->addr > prog->data_end || prog->data_end - place->addr < 4) {
            fprintf(stderr, PROGRAM_NAME ": the relocation at 0x%08x is outside the text and the data\n",
                    (unsigned) place->addr);
            return false;
        }
        free_from = place->addr + 4;

        uint32_t word = read_le32(prog->image + place->addr);

        switch (place->type) {
            case ELF_RELOC_ALM_32:
                if (word != place->value) {
                    fprintf(stderr, PROGRAM_NAME ": the word at 0x%08x is 0x%08x, and its relocation gives 0x%08x\n",
                            (unsigned) place->addr, (unsigned) word, (unsigned) place->value);
                    return false;
                }
                if (place->fixed) {
                    break;
                }
                if (!is_relocatable(prog, place)) {
                    return false;
                }

                write_be32(prog->image + place->addr, place->value);
                relocs[n++] = place->addr;
                break;

            case ELF_RELOC_ALM_LO16: {
                const place_t *upper = i + 1 < count ? &places[i + 1] : NULL;

                if (upper == NULL || upper->type != ELF_RELOC_ALM_HI16 || upper->addr != place->addr + 4 ||
                    upper->value != place->value || upper->fixed != place->fixed ||
                    prog->data_end - upper->addr < 4) {
                    fprintf(stderr, PROGRAM_NAME ": the `li` at 0x%08x has no `lih` of the same address right after it\n",
                            (unsigned) place->addr);
                    return false;
                }

                uint32_t upper_word = read_le32(prog->image + upper->addr);

                if ((place->addr & 3) != 0 ||
                    (word & 0xf0ff) != (CPU_MNEM_MOV | CPU_OPC_IMM) ||
                    (upper_word & 0xf0ff) != (CPU_MNEM_LIH | CPU_OPC_IMM) ||
                    ((word ^ upper_word) & 0x0f00) != 0 ||
                    (upper_word & 0xffff0000) != (place->value & 0xffff0000) || word >> 16 != (place->value & 0xffff)) {
                    fprintf(stderr, PROGRAM_NAME ": the words at 0x%08x are 0x%08x and 0x%08x, "
                                    "and their relocations give `li` and `lih` of 0x%08x into one register\n",
                            (unsigned) place->addr, (unsigned) word, (unsigned) upper_word, (unsigned) place->value);
                    return false;
                }

                // The two relocations of the linker are one of the format.
                ++i;
                free_from = upper->addr + 4;

                if (place->fixed) {
                    break;
                }
                if (!is_relocatable(prog, place)) {
                    return false;
                }

                relocs[n++] = place->addr | FLAT_ALM_PAIR;
                break;
            }

            case ELF_RELOC_ALM_HI16:
                fprintf(stderr, PROGRAM_NAME ": the `lih` at 0x%08x has no `li` of the same address right before it\n",
                        (unsigned) place->addr);
                return false;

            case ELF_RELOC_ALM_REL16:
                if (place->addr >= prog->text_size || place->value >= prog->text_size) {
                    fprintf(stderr, PROGRAM_NAME ": the jump or `call` at 0x%08x has one end outside the text\n",
                            (unsigned) place->addr);
                    return false;
                }
                break;

            default:
                fprintf(stderr, PROGRAM_NAME ": the relocation at 0x%08x has the unknown type %u\n",
                        (unsigned) place->addr, (unsigned) place->type);
                return false;
        }
    }

    *reloc_count = n;

    return true;
}

int main(int argc, char *argv[])
{
    int status = EXIT_FAILURE;

    program_t prog = { 0 };
    place_t *places = NULL;
    uint32_t *relocs = NULL;
    FILE *out_file = NULL;

    uint32_t stack_size = FLAT_STACK_SIZE;

    int arg = 1;
    if (argc - arg >= 2 && strcmp(argv[arg], "-s") == 0) {
        char *end = NULL;
        unsigned long value = strtoul(argv[arg + 1], &end, 0);
        if (end == argv[arg + 1] || *end != '\0' || value == 0 || value > FLAT_MAX_SIZE || (value & 3) != 0) {
            fprintf(stderr, PROGRAM_NAME ": invalid size of the stack: '%s'\n", argv[arg + 1]);
            return EXIT_FAILURE;
        }
        stack_size = (uint32_t) value;
        arg += 2;
    }

    if (argc - arg != 2) {
        fputs("Usage: " PROGRAM_NAME " [-s stack_size] path_to_program output_file\n", stderr);
        return EXIT_FAILURE;
    }

    prog.bytes = read_file(argv[arg], &prog.size);
    if (prog.bytes == NULL) {
        return EXIT_FAILURE;
    }

    if (prog.size < sizeof(prog.header)) {
        fputs(PROGRAM_NAME ": the file is too short for an ELF header\n", stderr);
        goto end;
    }
    memcpy(&prog.header, prog.bytes, sizeof(prog.header));

    if (!is_alm_program(&prog.header)) {
        fputs(PROGRAM_NAME ": the file is not a linked program for Alm\n", stderr);
        goto end;
    }

    if (!read_secs(&prog) || !lay_out(&prog)) {
        goto end;
    }

    // The first instruction is in the text, after the four free bytes.
    if (prog.header.entry < 4 || prog.header.entry >= prog.text_size || (prog.header.entry & 3) != 0) {
        fprintf(stderr, PROGRAM_NAME ": the program starts at 0x%08x, which is no instruction of its text\n",
                (unsigned) prog.header.entry);
        goto end;
    }

    size_t count = 0;
    if (!read_places(&prog, &places, &count)) {
        goto end;
    }

    size_t reloc_count = 0;
    relocs = (uint32_t *) malloc((count > 0 ? count : 1) * sizeof(uint32_t));
    if (relocs == NULL) {
        perror(PROGRAM_NAME ": not enough memory for the relocations");
        goto end;
    }
    if (!convert_places(&prog, places, count, relocs, &reloc_count)) {
        goto end;
    }

    // The places of the parts in the file. The text of the header counts
    // from the start of the file, so it includes the header itself.
    uint32_t data_start = FLAT_HEADER_SIZE + prog.text_size;
    uint32_t data_end   = FLAT_HEADER_SIZE + prog.data_end;
    uint32_t bss_end    = FLAT_HEADER_SIZE + prog.bss_end;

    uint8_t header[FLAT_HEADER_SIZE] = { 'b', 'F', 'L', 'T' };
    write_be32(header + 4,  FLAT_VERSION);
    write_be32(header + 8,  FLAT_HEADER_SIZE + prog.header.entry); // the first instruction
    write_be32(header + 12, data_start);
    write_be32(header + 16, data_end);
    write_be32(header + 20, bss_end);
    write_be32(header + 24, stack_size);
    write_be32(header + 28, data_end); // the relocations follow the data
    write_be32(header + 32, (uint32_t) reloc_count);
    write_be32(header + 36, FLAT_FLAG_RAM);
    // The date of the build and five free words stay zero, so that the same
    // program gives the same file.

    out_file = fopen(argv[arg + 1], "wb");
    if (out_file == NULL) {
        perror(PROGRAM_NAME ": failed to open the output file");
        goto end;
    }

    bool written = fwrite(header, sizeof(header), 1, out_file) == 1 &&
                   fwrite(prog.image, prog.data_end, 1, out_file) == 1;
    for (size_t i = 0; written && i < reloc_count; ++i) {
        uint8_t reloc[4];
        write_be32(reloc, relocs[i]);
        written = fwrite(reloc, sizeof(reloc), 1, out_file) == 1;
    }
    if (!written) {
        fputs(PROGRAM_NAME ": failed to write the flat file\n", stderr);
        goto end;
    }

    status = EXIT_SUCCESS;

end:
    if (out_file != NULL) {
        if (fclose(out_file) != 0) {
            perror(PROGRAM_NAME ": failed to finish the output file");
            status = EXIT_FAILURE;
        }
        if (status != EXIT_SUCCESS) {
            remove(argv[arg + 1]);
        }
    }

    free(relocs);
    free(places);
    free(prog.image);
    free(prog.secs);
    free((void *) prog.bytes);

    return status;
}
