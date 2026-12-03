/*
    What the bridge does with a byte typed on the serial port before it goes
    to the console of the chip, apart from the SDK, so that `test/` runs it on
    another computer. In the raw mode, for a debugger on the console, every
    byte goes to the chip unchanged, and what the chip prints comes back
    unchanged too (`putchar_raw` in `bridge.c`).
*/
#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdbool.h>
#include <stdint.h>

#define MONITOR_KEY 0x01 // Ctrl-A

// What a typed byte is for
typedef enum
{
    TYPED_CHIP,    // a byte for the chip, the one in `*out`
    TYPED_MONITOR, // the key that starts a line for the monitor
    TYPED_SKIP     // the line feed after a carriage return
} typed_t;

/*
    Sorts the byte `c` typed on the serial port; `was_return` says that the
    byte before it was a carriage return. Outside the raw mode the Enter key
    of a terminal, a carriage return, reaches the chip as a line feed, and a
    terminal that sends both has sent the line feed already.
*/
static inline typed_t console_typed(bool is_raw, uint8_t c, bool was_return, uint8_t *out)
{
    *out = c;
    if (is_raw) {
        return TYPED_CHIP;
    }
    if (c == MONITOR_KEY) {
        return TYPED_MONITOR;
    }
    if (c == '\n' && was_return) {
        return TYPED_SKIP;
    }
    if (c == '\r') {
        *out = '\n';
    }

    return TYPED_CHIP;
}

#endif
