/* Convert a linked Alm program to the ROM image used by the bridge. */

#define ASC_RUNTIME_RAM
#include "../../asc2-emulated/asc.h"

int main(int argc, char *argv[])
{
    if (argc == 5 && strcmp(argv[1], "--ram") == 0 && select_ram(argv[2])) {
        argv += 2;
        argc -= 2;
    }
    if (argc != 3) {
        fputs("Usage: asc_elf2fw [--ram size] program.elf image.bin\n", stderr);
        return EXIT_FAILURE;
    }
    firmware_t firmware = {0};
    FILE *in = fopen(argv[1], "rb");
    if (in == NULL) {
        perror(argv[1]);
        return EXIT_FAILURE;
    }
    bool ok = firmware_load_elf(in, &firmware);
    fclose(in);
    if (!ok) {
        return EXIT_FAILURE;
    }
    FILE *out = fopen(argv[2], "wb");
    if (out == NULL) {
        perror(argv[2]);
        firmware_free(&firmware);
        return EXIT_FAILURE;
    }
    bin_fmt_header_t header = {BIN_FMT_MAGIC, (uint32_t) firmware.data_sec_size,
                               (uint32_t) firmware.text_sec_size};
    ok = fwrite(&header, sizeof(header), 1, out) == 1 &&
         fwrite(firmware.image, 1, firmware.image_size, out) == firmware.image_size;
    if (fclose(out) != 0 || !ok) {
        perror(argv[2]);
        ok = false;
    }
    firmware_free(&firmware);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
