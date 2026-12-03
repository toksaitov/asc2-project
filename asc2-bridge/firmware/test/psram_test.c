// The probe and the test at start of `mem_psram.c` against a model of the
// PSRAM: 8 MB, 2 MB, 512 KB, none, and 8 MB with a stuck bit.

#include <stdio.h>
#include <string.h>

#include "../mem.h"
#include "psram_model.h"

// Sets up a model, starts the back end, and compares the size it reports
static int check(const char *name, uint32_t size, uint32_t stuck_at, uint32_t mask, uint32_t want)
{
    psram_model_init(size, stuck_at, mask);
    uint32_t got = mem_size();
    if (got != want) {
        printf("FAIL %s: size 0x%x, expected 0x%x\n", name, got, want);
        return 1;
    }

    // A word at the top and a byte below it pass through to the model
    mem_write(got - 4, 4, 0xC0FFEE11);
    mem_write(got - 5, 1, 0x7E);
    uint8_t out[5];
    mem_copy_out(out, got - 5, sizeof(out));
    if (mem_read(got - 4, 4) != 0xC0FFEE11 || out[0] != 0x7E || out[4] != 0xC0 || mem_read(0, 4) != 0) {
        printf("FAIL %s: RAM does not keep what was written\n", name);
        return 1;
    }

    printf("ok %s: size 0x%x\n", name, got);
    return 0;
}

int main(int argc, char **argv)
{
    // `mem_size` starts the back end once, so each case is a run of its own
    const char *c = argc > 1 ? argv[1] : "";
    if (strcmp(c, "8m") == 0) {
        return check("8m", 8u << 20, UINT32_MAX, 0, 8u << 20);
    } else if (strcmp(c, "2m") == 0) {
        return check("2m", 2u << 20, UINT32_MAX, 0, 2u << 20);
    } else if (strcmp(c, "small") == 0) {
        return check("small", 512u << 10, UINT32_MAX, 0, MEM_ARRAY_SIZE);
    } else if (strcmp(c, "none") == 0) {
        return check("none", 0, UINT32_MAX, 0, MEM_ARRAY_SIZE);
    } else if (strcmp(c, "stuck") == 0) {
        return check("stuck", 8u << 20, 0x123454, 1u << 13, MEM_ARRAY_SIZE);
    }
    printf("Invalid case '%s'\n", c);
    return 1;
}
