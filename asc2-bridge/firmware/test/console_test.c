// The console path of the bridge in the raw mode, for a debugger on the
// console: every byte value typed on the serial port reaches the CPU, and
// every one that the CPU prints reaches the port, unchanged, Ctrl-A and the
// carriage return among them. Outside the raw mode Ctrl-A goes to the
// monitor and a carriage return reaches the CPU as a line feed.

#include <stdio.h>
#include <stdlib.h>

#include "../console.h"
#include "../devices.h"

static bridge_t bridge;
static uint8_t bridge_high[HIGH_SIZE];

static void fail(const char *what, unsigned byte)
{
    fprintf(stderr, "FAILED: console_test, byte 0x%02x: %s\n", byte, what);
    exit(EXIT_FAILURE);
}

// Core 0's part for one typed byte: sorts it and gives the CPU what is for the chip
static void type_byte(bool is_raw, uint8_t c, bool was_return)
{
    uint8_t out;
    if (console_typed(is_raw, c, was_return, &out) != TYPED_CHIP) {
        fail("the byte does not go to the chip", c);
    }
    if (!bridge_put_con_input(&bridge, out)) {
        fail("the console's queue is full", c);
    }
}

// The CPU's read of the console's data register
static uint32_t cpu_read(void)
{
    uint32_t data = 0;
    bool is_lost = false;
    bridge_access(&bridge, HDR_KERNEL | (2 << HDR_SIZE_SHIFT), RP_CON_DATA_ADDR, 0, &data, &is_lost);
    return data;
}

static void cpu_print(uint8_t byte)
{
    uint32_t data = byte;
    bool is_lost = false;
    bridge_access(&bridge, HDR_KERNEL | HDR_WRITE | (2 << HDR_SIZE_SHIFT), RP_CON_DATA_ADDR, 0, &data, &is_lost);
}

int main(void)
{
    bridge.ram_size = mem_size();
    bridge.high = bridge_high;
    bridge_reset(&bridge);

    // Every value in the raw mode, each after a carriage return too, the
    // case in which a line feed is dropped outside it
    for (unsigned i = 0; i < 256; ++i) {
        for (int was_return = 0; was_return < 2; ++was_return) {
            type_byte(true, (uint8_t) i, was_return);
            if (cpu_read() != i) {
                fail("a typed byte reaches the CPU changed", i);
            }
        }
        cpu_print((uint8_t) i);
        uint8_t byte;
        if (!bridge_take_con_output(&bridge, &byte) || byte != i) {
            fail("a printed byte reaches the serial port changed", i);
        }
    }
    if (cpu_read() != RP_CON_NO_DATA || bridge.con_out_lost != 0) {
        fail("the console holds more bytes than were typed", 0);
    }

    // The same bytes outside the raw mode are the monitor's and the terminal's
    uint8_t out;
    if (console_typed(false, MONITOR_KEY, false, &out) != TYPED_MONITOR) {
        fail("Ctrl-A outside the raw mode does not start a line for the monitor", MONITOR_KEY);
    }
    if (console_typed(false, '\r', false, &out) != TYPED_CHIP || out != '\n') {
        fail("a carriage return outside the raw mode does not reach the chip as a line feed", '\r');
    }
    if (console_typed(false, '\n', true, &out) != TYPED_SKIP) {
        fail("the line feed of a CR LF outside the raw mode is not dropped", '\n');
    }

    printf("console_test: 256 byte values both ways in the raw mode, unchanged\n");
    return 0;
}
