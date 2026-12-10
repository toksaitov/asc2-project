/* Read a linked Alm program into the same ROM and RAM sections as a firmware image. */

static bool is_asc2_program(const elf_header_t *header)
{
    assert(header != NULL);

    return header->ident[0] == 0x7f && header->ident[1] == 'E' && header->ident[2] == 'L' && header->ident[3] == 'F' &&
           header->ident[4] == ELF_CLASS_32 && header->ident[5] == ELF_DATA_LSB &&
           header->type == ELF_TYPE_EXEC && header->machine == ELF_MACHINE_ALM;
}

static bool firmware_read_elf(const uint8_t *bytes, size_t size, firmware_t *firmware)
{
    elf_header_t header;
    if (size < sizeof(header)) {
        fputs("Invalid ELF: the file is too short for an ELF header\n", stderr);
        return false;
    }
    memcpy(&header, bytes, sizeof(header));

    if (!is_asc2_program(&header)) {
        fputs("Invalid ELF: the file is not a linked program for Almurut II\n", stderr);
        return false;
    }

    // The CPU starts at the first instruction of the boot ROM, so the entry
    // point of the program must be there. The object file with the start-up
    // code goes first on the command line of the linker.
    if (header.entry != FIRMWARE_TEXT_ADDR) {
        fprintf(stderr, "Invalid ELF: the program starts at 0x%08x, and the CPU starts at 0x%08x\n",
                (unsigned) header.entry, (unsigned) FIRMWARE_TEXT_ADDR);
        return false;
    }

    if (header.phentsize != sizeof(elf_prog_header_t) ||
        header.phoff > size || (size_t) header.phnum * sizeof(elf_prog_header_t) > size - header.phoff) {
        fputs("Invalid ELF: the program headers are not inside the file\n", stderr);
        return false;
    }

    const uint8_t *text_sec = NULL;
    uint32_t text_sec_size = 0;
    uint32_t text_mem_size = 0;

    const uint8_t *data_sec = NULL;
    uint32_t data_sec_size = 0;
    uint32_t data_mem_size = 0;

    for (size_t i = 0; i < header.phnum; ++i) {
        elf_prog_header_t part;
        memcpy(&part, bytes + header.phoff + i * sizeof(part), sizeof(part));

        if (part.type != ELF_PROG_LOAD || part.memsz == 0) {
            continue;
        }

        if (part.filesz > part.memsz || part.offset > size || part.filesz > size - part.offset) {
            fputs("Invalid ELF: a part of the program is not inside the file\n", stderr);
            return false;
        }

        if (part.vaddr == FIRMWARE_TEXT_ADDR && text_sec == NULL) {
            text_sec = bytes + part.offset;
            text_sec_size = part.filesz;
            text_mem_size = part.memsz;
        } else if (part.vaddr == FIRMWARE_DATA_ADDR && data_sec == NULL) {
            data_sec = bytes + part.offset;
            data_sec_size = part.filesz;
            data_mem_size = part.memsz;
        } else {
            fprintf(stderr, "Invalid ELF: a part of the program is at 0x%08x; "
                            "the text must be linked at 0x%08x and the data at 0x%08x\n",
                    (unsigned) part.vaddr, (unsigned) FIRMWARE_TEXT_ADDR, (unsigned) FIRMWARE_DATA_ADDR);
            return false;
        }
    }

    if (text_sec == NULL) {
        fputs("Invalid ELF: the program has no text\n", stderr);
        return false;
    }

    if (text_mem_size > MAX_FIRMWARE_TEXT_SIZE) {
        fprintf(stderr, "Invalid ELF: the text takes %u bytes, and the boot ROM has %u\n",
                (unsigned) text_mem_size, (unsigned) MAX_FIRMWARE_TEXT_SIZE);
        return false;
    }

    if (data_mem_size > MAX_FIRMWARE_DATA_SIZE) {
        fprintf(stderr, "Invalid ELF: the data takes %u bytes, and the RAM after 0x%08x has %u\n",
                (unsigned) data_mem_size, (unsigned) FIRMWARE_DATA_ADDR, (unsigned) MAX_FIRMWARE_DATA_SIZE);
        return false;
    }

    firmware->image_size = (size_t) text_sec_size + data_sec_size;
    firmware->image = (uint8_t *) malloc(firmware->image_size ? firmware->image_size : 1);
    if (firmware->image == NULL) {
        perror("Failed to allocate a firmware image");
        return false;
    }
    firmware->text_sec = firmware->image;
    firmware->text_sec_size = text_sec_size;
    firmware->data_sec = firmware->image + text_sec_size;
    firmware->data_sec_size = data_sec_size;
    memcpy(firmware->text_sec, text_sec, text_sec_size);
    if (data_sec_size != 0) {
        memcpy(firmware->data_sec, data_sec, data_sec_size);
    }
    return true;
}

static bool firmware_load_elf(FILE *file, firmware_t *firmware)
{
    long size;
    if (fseek(file, 0, SEEK_END) != 0 || (size = ftell(file)) < 0 || fseek(file, 0, SEEK_SET) != 0) {
        perror("Failed to measure the program");
        return false;
    }
    uint8_t *bytes = (uint8_t *) malloc((size_t) size);
    if (bytes == NULL) {
        perror("Failed to allocate space for the program");
        return false;
    }
    bool ok = fread(bytes, 1, (size_t) size, file) == (size_t) size;
    if (ok) {
        ok = firmware_read_elf(bytes, (size_t) size, firmware);
    } else {
        fputs("Failed to read the program\n", stderr);
    }
    free(bytes);
    return ok;
}
