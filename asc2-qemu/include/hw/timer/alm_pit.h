/*
 * The programmable interval timer of the Almurut II SoC, as `pit_t` of
 * `asc.h` has it, on line 0 of the PIC.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_TIMER_ALM_PIT_H
#define HW_TIMER_ALM_PIT_H

#include "hw/core/sysbus.h"
#include "qemu/timer.h"

#define TYPE_ALM_PIT "alm-pit"
OBJECT_DECLARE_SIMPLE_TYPE(AlmPITState, ALM_PIT)

#define ALM_PIT_DATA  0x40 // the counter port
#define ALM_PIT_CMD   0x43 // the command port
#define ALM_PIT_PORTS 4
#define ALM_PIT_IRQ   0

/*
 * One step of the counter on the board: PIT_PRESCALER of `asc.h`, 256
 * clocks of the chip at 12.5 MHz, in nanoseconds of the virtual clock.
 */
#define ALM_PIT_STEP_NS 20480

struct AlmPITState {
    SysBusDevice parent_obj;

    MemoryRegion io;
    qemu_irq irq;

    bool lockstep;    // the machine steps the counter once a turn
    QEMUTimer *timer; // otherwise this fires at the next request
    int64_t last_ns;  // the virtual time of the last step taken

    uint8_t freq_div_high; // the reload value, written high byte first
    uint8_t freq_div_low;
    uint16_t cnt;  // the counter: at 1, the next step requests
    uint8_t state; // which byte a write of the counter port sets
};

/* One turn of the PIT in lockstep, as `pit_step` of `asc.h` takes it. */
void alm_pit_step(AlmPITState *s);

#endif
