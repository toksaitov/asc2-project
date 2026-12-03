// Tests the bound of the load at reset (`bridge.c`): an image whose data
// section ends at the last byte below the bound loads, and one a byte
// longer is refused. With the 8 MB mode the bound is the paired window,
// 0x2C000, whatever the build's array holds, since the FPGA pairs only
// after the load; without it, the bridge's RAM.
//
// `bridge.c` needs the Pico SDK, so the Makefile takes the lines that set
// the bound into `load_end.h`, and checks that the live load and the kept
// image both refuse an image whose data is longer than
// `LOAD_END - IMAGE_DATA_ADDR`, which `data_fits` does here as they do.
// The Makefile builds the test with the mode, with the RAM that an RP2040
// keeps beside the FPGA, and without the mode.

#include <stdio.h>
#include <stdlib.h>

#include "devices.h"
#include "load_end.h"

#define LOW_PAIRED 0x2C000 // RAM below this is the bridge's once the FPGA has paired

static unsigned failed_cnt;

// Tells whether `bridge.c` loads an image whose data has `data_size` bytes
static bool data_fits(uint32_t data_size)
{
    return !(data_size > LOAD_END - IMAGE_DATA_ADDR);
}

static void expect_fits(uint32_t data_size, bool want, const char *what)
{
    bool fits = data_fits(data_size);
    if (fits != want) {
        fprintf(stderr, "FAILED: load_test: an image of 0x%x data bytes, %s, was %s\n", (unsigned) data_size, what,
                fits ? "loaded" : "refused");
        ++failed_cnt;
    }
}

int main(void)
{
#ifdef BRIDGE_PAIRED
    uint32_t end = LOW_PAIRED;
#else
    uint32_t end = mem_size();
#endif
    uint32_t room = end - IMAGE_DATA_ADDR; // bytes of the longest data section

    if ((uint32_t) LOAD_END != end) {
        fprintf(stderr, "FAILED: load_test: the load ends at 0x%x, not at 0x%x\n", (unsigned) LOAD_END, (unsigned) end);
        ++failed_cnt;
    }

    // From below the bound, and from above it
    expect_fits(0, true, "empty");
    expect_fits(room - 1, true, "ending two bytes below the bound");
    expect_fits(room, true, "ending at the last byte below the bound");
    expect_fits(room + 1, false, "one byte past the bound");
    expect_fits(room + 4, false, "one word past the bound");
    if (end < mem_size()) {
        expect_fits(mem_size() - IMAGE_DATA_ADDR, false, "to the end of the bridge's RAM");
    }
    expect_fits(0xFFFFFFFFu, false, "of the largest size");

    if (failed_cnt != 0) {
        return EXIT_FAILURE;
    }
    printf("load_test: the load ends at 0x%x with RAM of 0x%x: the last byte below it loads, a byte more is refused\n",
           (unsigned) end, (unsigned) mem_size());

    return EXIT_SUCCESS;
}
