// The array back end of `mem.h`: the RAM of the chip is an array in the
// RAM of the microcontroller.

#include <string.h>

#include "mem.h"

// The firmware puts the functions of core 1 in RAM; a test on another
// computer builds them as they are
#if PICO_ON_DEVICE
#include "pico.h"
#define MEM_CORE1(name) __not_in_flash_func(name)
#else
#define MEM_CORE1(name) name
#endif

// The words of RAM, and the same as bytes
static uint32_t ram_words[MEM_ARRAY_SIZE / 4];
static uint8_t *const ram = (uint8_t *) ram_words;

uint32_t mem_size(void)
{
    return MEM_ARRAY_SIZE;
}

// The loops copy byte by byte: the firmware builds them so that they call no
// `memcpy`, which lies in the flash. A word at a multiple of 4 is one load,
// since the microcontroller is little-endian as the bus is: a blit reads
// 256 words while the FPGA waits for its answer.
uint32_t MEM_CORE1(mem_read)(uint32_t addr, uint32_t size)
{
    if (size == 4 && (addr & 3) == 0) {
        return ram_words[addr >> 2];
    }

    const uint8_t *bytes = ram + addr;
    uint32_t value = 0;
    for (uint32_t i = 0; i < size; ++i) {
        value |= (uint32_t) bytes[i] << (8 * i);
    }

    return value;
}

void MEM_CORE1(mem_write)(uint32_t addr, uint32_t size, uint32_t value)
{
    uint8_t *bytes = ram + addr;
    for (uint32_t i = 0; i < size; ++i) {
        bytes[i] = (uint8_t) (value >> (8 * i));
    }
}

void mem_copy_in(uint32_t addr, const void *src, uint32_t len)
{
    memcpy(ram + addr, src, len);
}

void mem_copy_out(void *dst, uint32_t addr, uint32_t len)
{
    memcpy(dst, ram + addr, len);
}
