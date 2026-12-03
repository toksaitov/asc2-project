/*
    The test of the wires between the bridge and the chip, which the bridge
    runs at power-on and for the monitor's `wires`, with the chip held in
    reset. Apart from the SDK, so that `test/` runs it on a model of the
    wires around the chip itself.

    A wire of the bus that is stuck at a level, or joined to another, would
    change bytes on their way with nobody to see it. The test takes every
    wire that the bridge can see with the chip in reset, in two steps, and
    stops at the first wire that fails:

    1. Pulls. The bridge lets go of every wire and pulls it up, and then
       down. A wire that the bridge drives must follow the pull, since the
       chip in reset drives none of them: the eight bytes of the bus and
       ACK. A wire of the chip must stay low, since the chip in reset holds
       it low: REQ, UIO_OE, and on the demo board FRAME and BUS_OFF.
    2. Levels. The bridge drives one of the bytes of the bus and ACK, nine
       wires, at a time, to 1 and then to 0, and pulls the other eight the
       other way. The driven wire must take its level, and a wire that
       follows it is joined to it. No two wires are ever driven against
       each other, not even two that are joined.

    The pulls come first, so that the bridge never drives a wire that
    something else holds at a level. At the end of a pass each wire is left
    as the run of the chip takes it: the bus and the wires of the chip as
    inputs with their pulls, ACK driven low. After a failure ACK stays
    pulled down, as `chip_halt` leaves it, and the bridge drives none of
    the wires.

    A wire of the bus that is cut between the two sides passes: the bridge
    sees its own end only, and the chip in reset drives none of the bus.
*/
#ifndef WIRES_H
#define WIRES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "pins.h"

// Who drives a wire while the chip runs
typedef enum
{
    WIRE_BRIDGE, // the bridge, or both sides as the bus: the chip in reset drives none
    WIRE_CHIP    // the chip, which holds it low in its reset
} wire_kind_t;

typedef struct
{
    const char *name; // the name in the chip's `info.yaml`
    uint32_t pin;
    wire_kind_t kind;
} wire_t;

// The bridge's wires come first, the eight of the bus in their order
static const wire_t wires[] = {
    {"D0", PIN_UIO + 0, WIRE_BRIDGE},
    {"D1", PIN_UIO + 1, WIRE_BRIDGE},
    {"D2", PIN_UIO + 2, WIRE_BRIDGE},
    {"D3", PIN_UIO + 3, WIRE_BRIDGE},
    {"D4", PIN_UIO + 4, WIRE_BRIDGE},
    {"D5", PIN_UIO + 5, WIRE_BRIDGE},
    {"D6", PIN_UIO + 6, WIRE_BRIDGE},
    {"D7", PIN_UIO + 7, WIRE_BRIDGE},
    {"ACK", PIN_ACK, WIRE_BRIDGE},
    {"REQ", PIN_REQ, WIRE_CHIP},
    {"UIO_OE", PIN_CHIP_DRIVES, WIRE_CHIP},
#ifdef PIN_FRAME
    {"FRAME", PIN_FRAME, WIRE_CHIP},
#endif
#ifdef PIN_BUS_OFF
    {"BUS_OFF", PIN_BUS_OFF, WIRE_CHIP},
#endif
};

#define WIRES        (sizeof(wires) / sizeof(wires[0]))
#define WIRES_DRIVEN 9 // the wires of the bridge: the bus and ACK
#define WIRES_BUS    8

/*
    What the test does with a pin, which the file that includes this one
    defines: on the board with the SDK, in `test/` on the model.
*/
static void wire_pull(uint32_t pin, bool is_up);  // lets go of the pin and pulls it up or down
static void wire_drive(uint32_t pin, bool level); // drives the pin
static bool wire_read(uint32_t pin);              // the level of the pin
static void wire_wait(void);                      // the time for each wire to reach its level

/*
    Runs the test with the chip held in reset. Returns true if every wire
    has passed; otherwise `why` names the first wire that has failed and
    what the bridge has seen on it.
*/
static bool wires_test(char *why, size_t size)
{
    bool is_good = true;
    why[0] = '\0';

    // 1. Pulls, up and then down
    for (uint32_t step = 0; step < 2 && is_good; ++step) {
        bool is_up = step == 0;
        for (uint32_t i = 0; i < WIRES; ++i) {
            wire_pull(wires[i].pin, is_up);
        }
        wire_wait();
        for (uint32_t i = 0; i < WIRES && is_good; ++i) {
            bool level = wire_read(wires[i].pin);
            bool is_chip = wires[i].kind == WIRE_CHIP;
            if (level != (is_up && !is_chip)) {
                snprintf(why, size, "%s reads %d with the pull-%s: %s", wires[i].name, (int) level,
                         is_up ? "up" : "down",
                         is_up && is_chip ? "the chip in reset does not hold it low" :
                         level ? "something holds it high" : "something holds it low");
                is_good = false;
            }
        }
    }

    // 2. Levels: one wire driven at a time, D0 to D7 and then ACK, to 1 and
    // then to 0, and the others pulled the other way. The others let go
    // first, so that two wires are never driven at once.
    for (uint32_t n = 0; n < 2 * WIRES_DRIVEN && is_good; ++n) {
        uint32_t driven = n % WIRES_DRIVEN;
        bool level = n < WIRES_DRIVEN;
        for (uint32_t i = 0; i < WIRES_DRIVEN; ++i) {
            if (i != driven) {
                wire_pull(wires[i].pin, !level);
            }
        }
        wire_drive(wires[driven].pin, level);
        wire_wait();
        for (uint32_t i = 0; i < WIRES_DRIVEN && is_good; ++i) {
            bool read = wire_read(wires[i].pin);
            if (i == driven && read != level) {
                snprintf(why, size, "%s reads %d while the bridge drives it %d", wires[i].name, (int) read, (int) level);
                is_good = false;
            } else if (i != driven && read == level) {
                snprintf(why, size, "%s reads %d while the bridge drives %s %d and pulls it to %d: the two are joined",
                         wires[i].name, (int) read, wires[driven].name, (int) level, (int) !level);
                is_good = false;
            }
        }
    }

    // The rest of a held chip
    for (uint32_t i = 0; i < WIRES; ++i) {
        if (i < WIRES_BUS) {
            wire_pull(wires[i].pin, BUS_PULL_UP);
        } else if (wires[i].kind == WIRE_CHIP || !is_good) {
            wire_pull(wires[i].pin, false);
        } else {
            wire_drive(wires[i].pin, false);
        }
    }

    return is_good;
}

#endif
