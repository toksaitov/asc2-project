// The model of the PSRAM that `psram_test.c` builds `mem_psram.c` against

#ifndef PSRAM_MODEL_H
#define PSRAM_MODEL_H

#include <stdbool.h>
#include <stdint.h>

// A PSRAM of `size` bytes, 0 for none, with the bits of `mask` stuck at 1 in
// the word at `stuck_at`
void psram_model_init(uint32_t size, uint32_t stuck_at, uint32_t mask);

bool psram_model_start(void);
uint32_t psram_model_get(uint32_t addr);
void psram_model_put(uint32_t addr, uint32_t value);
uint8_t psram_model_get8(uint32_t addr);
void psram_model_put8(uint32_t addr, uint8_t value);

#endif
