/*
    check: reads back the flat file that alm-elf2flt has made from the program
    of `prog.h`, and loads it as the kernel does.

    First it compares every word of the header, the text, the data, and the
    relocations with what `prog.h` says of the program. Then it loads the
    file at two addresses in an array that stands for RAM, in the steps of
    load_flat_file() of fs/binfmt_flat.c. The functions that read and write a
    place there are the kernel's own, of
    `linux/arch/alm/include/asm/flat.h`, compiled for this computer, which
    must keep the low byte of a word first, as Alm does. After each load it
    compares every byte of the program in memory with the linked program in
    which each address was moved here, by the rule of the format.

    The second argument is the size of the stack that alm-elf2flt was given.
*/

#include "prog.h"

// The two files of `include/` that stand for the kernel's, and then the
// file of the kernel as the kernel compiles it
#include <linux/uaccess.h>
#include <asm/byteorder.h>

#define __KERNEL__
#include "../../../linux/arch/alm/include/asm/flat.h"

#define PROGRAM_NAME "check"

/* The Flat Format */

#define FLAT_HEADER_SIZE 64
#define FLAT_HEADER_WORDS (FLAT_HEADER_SIZE / 4)
#define FLAT_DATA_ALIGN 32 // of fs/binfmt_flat.c

// Where the two loads put the file. The kernel gets whole pages, so the
// header is at the start of one. The second address makes the sum of the
// lower halves of an address and of the place of the program carry into the
// upper half.
#define LOAD_ADDR_1 0x00100000
#define LOAD_ADDR_2 0x0065f000

static uint8_t *file;
static size_t file_size;

static uint32_t read_be32(const uint8_t *bytes)
{
    return (uint32_t) bytes[0] << 24 | (uint32_t) bytes[1] << 16 | (uint32_t) bytes[2] << 8 | (uint32_t) bytes[3];
}

// The number of the places that the kernel must change.
static size_t count_relocated(void)
{
    size_t count = 0;
    for (size_t i = 0; i < PROG_RELOCS; ++i) {
        if (prog_is_relocated(&prog_relocs[i])) {
            ++count;
        }
    }

    return count;
}

/* The File */

static bool check_header(uint32_t stack_size)
{
    const struct
    {
        const char *name;
        uint32_t expected;
    } words[FLAT_HEADER_WORDS] = {
        { "magic",        0x62464c54 }, // "bFLT"
        { "rev",          4 },
        { "entry",        FLAT_HEADER_SIZE + PROG_ENTRY },
        { "data_start",   FLAT_HEADER_SIZE + PROG_FLAT_TEXT_SIZE },
        { "data_end",     FLAT_HEADER_SIZE + PROG_FLAT_DATA_END },
        { "bss_end",      FLAT_HEADER_SIZE + PROG_FLAT_BSS_END },
        { "stack_size",   stack_size },
        { "reloc_start",  FLAT_HEADER_SIZE + PROG_FLAT_DATA_END },
        { "reloc_count",  (uint32_t) count_relocated() },
        { "flags",        1 },          // FLAT_FLAG_RAM
        { "build_date",   0 },
        { "filler[0]",    0 },
        { "filler[1]",    0 },
        { "filler[2]",    0 },
        { "filler[3]",    0 },
        { "filler[4]",    0 }
    };

    if (file_size < FLAT_HEADER_SIZE) {
        printf("FAILED: header (the file has %zu bytes)\n", file_size);
        return false;
    }

    for (size_t i = 0; i < FLAT_HEADER_WORDS; ++i) {
        uint32_t word = read_be32(file + i * 4);
        if (word != words[i].expected) {
            printf("FAILED: header (%s is 0x%08x, expected 0x%08x)\n",
                   words[i].name, (unsigned) word, (unsigned) words[i].expected);
            return false;
        }
    }

    printf("passed: header (%d words)\n", FLAT_HEADER_WORDS);

    return true;
}

// The text and the data of the file are the linked program in which every
// word that the kernel must change has its high byte first, and the
// relocations are the places in the order of their addresses.
static bool check_contents(void)
{
    size_t expected_size = FLAT_HEADER_SIZE + PROG_FLAT_DATA_END + count_relocated() * 4;
    if (file_size != expected_size) {
        printf("FAILED: contents (the file has %zu bytes, expected %zu)\n", file_size, expected_size);
        return false;
    }

    static uint8_t image[PROG_FLAT_DATA_END];
    prog_link(image);

    const uint8_t *relocs = file + FLAT_HEADER_SIZE + PROG_FLAT_DATA_END;
    size_t n = 0;

    for (size_t i = 0; i < PROG_RELOCS; ++i) {
        const prog_reloc_t *reloc = &prog_relocs[i];
        if (!prog_is_relocated(reloc)) {
            continue;
        }

        uint32_t expected = reloc->addr;
        if (reloc->type == ELF_RELOC_ALM_32) {
            uint32_t value = prog_value(reloc);
            image[reloc->addr]     = (uint8_t) (value >> 24);
            image[reloc->addr + 1] = (uint8_t) (value >> 16);
            image[reloc->addr + 2] = (uint8_t) (value >> 8);
            image[reloc->addr + 3] = (uint8_t) value;
        } else {
            expected |= FLAT_ALM_PAIR;
        }

        uint32_t relval = read_be32(relocs + n * 4);
        if (relval != expected) {
            printf("FAILED: contents (the relocation %zu is 0x%08x, expected 0x%08x)\n",
                   n, (unsigned) relval, (unsigned) expected);
            return false;
        }
        ++n;
    }

    for (size_t i = 0; i < PROG_FLAT_DATA_END; ++i) {
        if (file[FLAT_HEADER_SIZE + i] != image[i]) {
            printf("FAILED: contents (the byte at 0x%08zx of the program is 0x%02x, expected 0x%02x)\n",
                   i, file[FLAT_HEADER_SIZE + i], image[i]);
            return false;
        }
    }

    printf("passed: text, data, and %zu relocations in the file\n", n);

    return true;
}

/* The Load */

// What load_flat_file() keeps of a program in `struct lib_info`
typedef struct load
{
    uint32_t start_code;
    uint32_t start_data;
    uint32_t start_brk;
    uint32_t text_len;
} load_t;

// calc_reloc() of fs/binfmt_flat.c: the address in memory of the address
// `r` of the program.
static bool calc_reloc(uint32_t r, const load_t *load, uint32_t *addr)
{
    if (r > load->start_brk - load->start_data + load->text_len) {
        return false;
    }

    *addr = r < load->text_len ? r + load->start_code : r - load->text_len + load->start_data;

    return true;
}

static bool check_load(uint32_t textpos)
{
    bool passed = false;

    // The header, as load_flat_file() reads it
    uint32_t text_len  = read_be32(file + 12);
    uint32_t data_len  = read_be32(file + 16) - read_be32(file + 12);
    uint32_t bss_len   = read_be32(file + 20) - read_be32(file + 16);
    uint32_t stack_len = read_be32(file + 24);
    uint32_t relocs    = read_be32(file + 32);
    uint32_t flags     = read_be32(file + 36);
    uint32_t full_data = data_len + relocs * 4;

    // The memory of the program: the text with the header, the word that
    // the kernel keeps before the data, the data, and after it the larger of
    // the relocations and of the variables without a value with the stack
    uint32_t extra = bss_len + stack_len > relocs * 4 ? bss_len + stack_len : relocs * 4;
    uint32_t len = text_len + data_len + extra + 4;
    len = (len + 4095) & ~(uint32_t) 4095;

    uint8_t *ram = (uint8_t *) calloc(len, 1);
    if (ram == NULL) {
        perror(PROGRAM_NAME ": not enough memory for the program");
        return false;
    }

    uint32_t realdatastart = textpos + text_len;
    uint32_t datapos = (realdatastart + 4 + FLAT_DATA_ALIGN - 1) & ~(uint32_t) (FLAT_DATA_ALIGN - 1);
    uint32_t reloc = datapos + (read_be32(file + 28) - text_len);

    memcpy(ram, file, text_len);
    memcpy(ram + (datapos - textpos), file + text_len, full_data);

    load_t load = {
        .start_code = textpos + FLAT_HEADER_SIZE,
        .start_data = datapos,
        .start_brk  = datapos + data_len + bss_len,
        .text_len   = text_len - FLAT_HEADER_SIZE
    };

    // The loop of load_flat_file() over the relocations
    for (uint32_t i = 0; i < relocs; ++i) {
        uint32_t relval = read_be32(ram + (reloc - textpos) + i * 4);
        uint32_t addr = flat_get_relocate_addr(relval);
        uint32_t place = 0;

        if (!calc_reloc(addr, &load, &place)) {
            printf("FAILED: load at 0x%08x (the relocation %u names 0x%08x, outside the program)\n",
                   (unsigned) textpos, (unsigned) i, (unsigned) addr);
            goto end;
        }
        u32 *rp = (u32 *) (ram + (place - textpos));

        if (flat_get_addr_from_rp(rp, relval, flags, &addr) != 0) {
            goto end;
        }

        if (addr != 0) {
            addr = ntohl(addr);
            if (!calc_reloc(addr, &load, &addr)) {
                printf("FAILED: load at 0x%08x (the place at 0x%08x holds 0x%08x, outside the program)\n",
                       (unsigned) textpos, (unsigned) flat_get_relocate_addr(relval), (unsigned) addr);
                goto end;
            }

            if (flat_put_addr_at_rp(rp, addr, relval) != 0) {
                goto end;
            }
        }
    }

    // The linked program with every address moved by the rule of the
    // format: an address of the text by where the text is, an address from
    // the end of the text on by where the data is.
    static uint8_t image[PROG_FLAT_DATA_END];
    prog_link(image);

    size_t words = 0;
    size_t pairs = 0;

    for (size_t i = 0; i < PROG_RELOCS; ++i) {
        const prog_reloc_t *reloc_i = &prog_relocs[i];
        if (!prog_is_relocated(reloc_i)) {
            continue;
        }

        uint32_t value = prog_value(reloc_i);
        uint8_t *place = image + reloc_i->addr;

        value = value < PROG_FLAT_TEXT_SIZE ? load.start_code + value
                                            : load.start_data + (value - PROG_FLAT_TEXT_SIZE);

        if (reloc_i->type == ELF_RELOC_ALM_32) {
            prog_write32(place, value);
            ++words;
        } else {
            prog_write32(place, (prog_read32(place) & 0x0000ffff) | value << 16);
            prog_write32(place + 4, (prog_read32(place + 4) & 0x0000ffff) | (value & 0xffff0000));
            ++pairs;
        }
    }

    for (size_t i = 0; i < PROG_FLAT_DATA_END; ++i) {
        uint32_t addr = i < PROG_FLAT_TEXT_SIZE ? load.start_code + (uint32_t) i
                                                : load.start_data + ((uint32_t) i - PROG_FLAT_TEXT_SIZE);

        if (ram[addr - textpos] != image[i]) {
            printf("FAILED: load at 0x%08x (the byte at 0x%08zx of the program is 0x%02x in memory, expected 0x%02x)\n",
                   (unsigned) textpos, i, ram[addr - textpos], image[i]);
            goto end;
        }
    }

    printf("passed: load at 0x%08x (the data at 0x%08x; %zu words and %zu pairs moved)\n",
           (unsigned) textpos, (unsigned) datapos, words, pairs);
    passed = true;

end:
    free(ram);

    return passed;
}

int main(int argc, char *argv[])
{
    int status = EXIT_FAILURE;

    if (argc != 3) {
        fputs("Usage: " PROGRAM_NAME " flat_file stack_size\n", stderr);
        return EXIT_FAILURE;
    }

    const uint32_t one = 1;
    if (*(const uint8_t *) &one != 1) {
        fputs(PROGRAM_NAME ": this computer keeps the high byte of a word first, and Alm the low one\n", stderr);
        return EXIT_FAILURE;
    }

    FILE *in_file = fopen(argv[1], "rb");
    if (in_file == NULL) {
        perror(PROGRAM_NAME ": failed to open the flat file");
        return EXIT_FAILURE;
    }

    long size = 0;
    if (fseek(in_file, 0, SEEK_END) != 0 || (size = ftell(in_file)) < 0 || fseek(in_file, 0, SEEK_SET) != 0) {
        perror(PROGRAM_NAME ": failed to find the size of the flat file");
        goto end;
    }

    file_size = (size_t) size;
    file = (uint8_t *) malloc(file_size > 0 ? file_size : 1);
    if (file == NULL) {
        perror(PROGRAM_NAME ": not enough memory to read the flat file");
        goto end;
    }
    if (file_size > 0 && fread(file, file_size, 1, in_file) != 1) {
        fputs(PROGRAM_NAME ": failed to read the flat file\n", stderr);
        goto end;
    }

    uint32_t stack_size = (uint32_t) strtoul(argv[2], NULL, 0);

    if (check_header(stack_size) && check_contents() && check_load(LOAD_ADDR_1) && check_load(LOAD_ADDR_2)) {
        status = EXIT_SUCCESS;
    }

end:
    free(file);
    fclose(in_file);

    return status;
}
