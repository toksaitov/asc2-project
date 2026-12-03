// A model of the PSRAM behind the XIP window of an RP2350, for the test of
// `mem_psram.c` on another computer: it wraps round at its size as the real
// part does, and may have one bit stuck.

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "psram_model.h"

static uint8_t *cells;
static uint32_t cells_size;              // 0: no PSRAM, the ID reads wrong
static uint32_t stuck_addr = UINT32_MAX; // the word with the stuck bit
static uint32_t stuck_mask;

void psram_model_init(uint32_t size, uint32_t stuck_at, uint32_t mask)
{
    cells_size = size;
    cells = size != 0 ? calloc(size, 1) : NULL;
    stuck_addr = stuck_at;
    stuck_mask = mask;
}

bool psram_model_start(void)
{
    return cells != NULL;
}

uint8_t psram_model_get8(uint32_t addr)
{
    addr %= cells_size;
    uint8_t byte = cells[addr];
    if (addr / 4 == stuck_addr / 4) {
        byte |= (uint8_t) (stuck_mask >> (8 * (addr % 4)));
    }

    return byte;
}

void psram_model_put8(uint32_t addr, uint8_t value)
{
    cells[addr % cells_size] = value;
}

uint32_t psram_model_get(uint32_t addr)
{
    uint32_t value = 0;
    for (uint32_t i = 0; i < 4; ++i) {
        value |= (uint32_t) psram_model_get8(addr + i) << (8 * i);
    }

    return value;
}

void psram_model_put(uint32_t addr, uint32_t value)
{
    for (uint32_t i = 0; i < 4; ++i) {
        psram_model_put8(addr + i, (uint8_t) (value >> (8 * i)));
    }
}
