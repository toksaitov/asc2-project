/*
    The RAM that the bridge serves to the chip, behind five functions. The
    rest of the firmware reaches a byte of RAM only through them, so that
    the bytes may live elsewhere than in the microcontroller's own RAM.

    A back end, one `mem_*.c` file chosen at build time, defines them:
    `mem_array.c` keeps RAM in an array of the microcontroller. Addresses
    are physical, from 0 to `mem_size()`; the caller checks them. Values are
    little-endian, as on the bus.

    Core 1 calls `mem_read` and `mem_write` while it answers the bus, so the
    firmware keeps them in RAM. The other three are for core 0.
*/
#ifndef MEM_H
#define MEM_H

#include <stdbool.h>
#include <stdint.h>

// Amount of RAM in the array: 192 KB, or the bytes that an RP2040 keeps
// beside an FPGA that has the rest (`CMakeLists.txt`)
#ifdef BRIDGE_WINDOW
#define MEM_ARRAY_SIZE BRIDGE_WINDOW
// The array has whole pages of the machine, 0x1000 bytes (RP_PAGE_SIZE of
// devices.h), as mem_size() promises: a size that is not would report bytes
// past its end as RAM, or let a page of the blits run past it
#if (BRIDGE_WINDOW) % 0x1000 != 0
#error "BRIDGE_WINDOW must be a multiple of the page, 0x1000"
#endif
#else
#define MEM_ARRAY_SIZE 0x30000
#endif

// Returns the amount of RAM in bytes, a multiple of the page size
uint32_t mem_size(void);
// In the build with a PSRAM (mem_psram.c): whether the RAM is in it, and not in the array
bool mem_is_psram(void);

// Reads `size` bytes, 1 to 4, at `addr`
uint32_t mem_read(uint32_t addr, uint32_t size);

// Writes the low `size` bytes of `value`, 1 to 4, at `addr`
void mem_write(uint32_t addr, uint32_t size, uint32_t value);

// Copies `len` bytes from `src` into RAM at `addr`
void mem_copy_in(uint32_t addr, const void *src, uint32_t len);

// Copies `len` bytes of RAM at `addr` to `dst`
void mem_copy_out(void *dst, uint32_t addr, uint32_t len);

#endif
